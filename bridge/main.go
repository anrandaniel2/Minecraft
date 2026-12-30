// Obsidian networking core (Go service).
//
// Speaks the bridge protocol documented in docs/BRIDGE.md: length-prefixed
// JSON events over one local TCP connection from the C++ client. This
// process owns the RakNet/Bedrock network session; the C++ client owns
// simulation, rendering and world storage.
//
// Current scope: bridge framing + RakNet offline handshake. After a
// successful handshake we emit "raknet_connected" and then an explicit
// error event for the not-yet-implemented Bedrock packet session
// (login/encryption/packet translation) instead of pretending to play.
// See docs/BRIDGE.md for the integration roadmap.
package main

import (
	"encoding/binary"
	"encoding/json"
	"flag"
	"fmt"
	"io"
	"log"
	"net"
	"sync"
)

const maxFrameBytes = 16 << 20 // matches the C++ bridge client's bound

type event map[string]any

func writeEvent(w io.Writer, ev event) error {
	payload, err := json.Marshal(ev)
	if err != nil {
		return err
	}
	var lenBuf [4]byte
	binary.BigEndian.PutUint32(lenBuf[:], uint32(len(payload)))
	if _, err := w.Write(lenBuf[:]); err != nil {
		return err
	}
	_, err = w.Write(payload)
	return err
}

func readEvent(r io.Reader) (event, error) {
	var lenBuf [4]byte
	if _, err := io.ReadFull(r, lenBuf[:]); err != nil {
		return nil, err
	}
	n := binary.BigEndian.Uint32(lenBuf[:])
	if n > maxFrameBytes {
		return nil, fmt.Errorf("bridge frame too large: %d bytes", n)
	}
	payload := make([]byte, n)
	if _, err := io.ReadFull(r, payload); err != nil {
		return nil, err
	}
	var ev event
	if err := json.Unmarshal(payload, &ev); err != nil {
		return nil, fmt.Errorf("invalid bridge JSON: %w", err)
	}
	return ev, nil
}

func evString(ev event, key string) string {
	if v, ok := ev[key].(string); ok {
		return v
	}
	return ""
}

func evInt(ev event, key string, fallback int) int {
	switch v := ev[key].(type) {
	case float64:
		return int(v)
	case string:
		var n int
		if _, err := fmt.Sscanf(v, "%d", &n); err == nil {
			return n
		}
	}
	return fallback
}

// client serves one connected C++ bridge client.
type client struct {
	conn net.Conn
	mtu  int

	writeMu sync.Mutex
	udpMu   sync.Mutex
	udp     *net.UDPConn
}

func (c *client) send(ev event) {
	c.writeMu.Lock()
	defer c.writeMu.Unlock()
	if err := writeEvent(c.conn, ev); err != nil {
		log.Printf("[bridge] write to client failed: %v", err)
	}
}

func (c *client) setUDP(u *net.UDPConn) {
	c.udpMu.Lock()
	defer c.udpMu.Unlock()
	c.udp = u
}

func (c *client) closeUDP() {
	c.udpMu.Lock()
	defer c.udpMu.Unlock()
	if c.udp != nil {
		c.udp.Close()
		c.udp = nil
	}
}

func (c *client) hasUDP() bool {
	c.udpMu.Lock()
	defer c.udpMu.Unlock()
	return c.udp != nil
}

// drainUDP discards post-handshake server frames until the socket closes.
// Connected-mode RakNet framing (reliability/ordering/fragmentation) and
// the Bedrock packet session on top of it are not implemented yet; see
// docs/BRIDGE.md. Logging keeps the gap visible instead of silent drops.
func (c *client) drainUDP() {
	c.udpMu.Lock()
	conn := c.udp
	c.udpMu.Unlock()
	if conn == nil {
		return
	}
	buf := make([]byte, 2048)
	for {
		n, err := conn.Read(buf)
		if err != nil {
			return
		}
		id := byte(0)
		if n > 0 {
			id = buf[0]
		}
		log.Printf("[raknet] post-handshake frame: id=0x%02x len=%d (connected-mode/Bedrock session [[gap]] not implemented)", id, n)
	}
}

func (c *client) handleConnect(ev event) {
	host := evString(ev, "host")
	port := evInt(ev, "port", 19132)
	username := evString(ev, "username")
	log.Printf("[bridge] connect requested: %s:%d user=%q", host, port, username)
	c.closeUDP()

	udp, serverGUID, motd, err := handshake(host, port, c.mtu)
	if err != nil {
		log.Printf("[raknet] handshake failed: %v", err)
		c.send(event{"kind": "error", "message": err.Error()})
		return
	}
	c.setUDP(udp)
	log.Printf("[raknet] connected to %s:%d guid=%d motd=%q", host, port, serverGUID, motd)
	c.send(event{"kind": "raknet_connected", "server_guid": serverGUID, "motd": motd})
	c.send(event{
		"kind":    "error",
		"message": "Bedrock login/packet session not yet implemented in Go core [[gap]] (see docs/BRIDGE.md); RakNet transport is up",
	})
	go c.drainUDP()
}

func serveClient(conn net.Conn, mtu int) {
	c := &client{conn: conn, mtu: mtu}
	defer conn.Close()
	defer c.closeUDP()
	log.Printf("[bridge] client connected from %s", conn.RemoteAddr())
	for {
		ev, err := readEvent(conn)
		if err != nil {
			if err != io.EOF {
				log.Printf("[bridge] client read ended: %v", err)
			}
			return
		}
		switch evString(ev, "kind") {
		case "connect":
			go c.handleConnect(ev)
		case "disconnect":
			log.Printf("[bridge] disconnect requested")
			c.closeUDP()
		case "move_player", "text", "resource_pack_response":
			if c.hasUDP() {
				log.Printf("[bridge] %s received but Bedrock session [[gap]] not yet implemented; dropping", evString(ev, "kind"))
			} else {
				log.Printf("[bridge] %s received before connect; dropping", evString(ev, "kind"))
			}
		default:
			log.Printf("[bridge] unknown event kind %q", evString(ev, "kind"))
		}
	}
}

func main() {
	listen := flag.String("listen", "127.0.0.1:19133", "bridge TCP listen address")
	mtu := flag.Int("mtu", 1400, "RakNet MTU for the offline handshake")
	flag.Parse()

	ln, err := net.Listen("tcp", *listen)
	if err != nil {
		log.Fatalf("[bridge] listen %s: %v", *listen, err)
	}
	log.Printf("[bridge] obsidian networking core listening on %s (mtu=%d)", *listen, *mtu)
	for {
		conn, err := ln.Accept()
		if err != nil {
			log.Printf("[bridge] accept failed: %v", err)
			continue
		}
		go serveClient(conn, *mtu)
	}
}
