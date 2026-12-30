package main

// RakNet offline handshake (unconnected ping/pong, OpenConnection
// Request1/Reply1, Request2/Reply2) against a Bedrock Dedicated Server.
//
// Byte layouts mirror src/networking/raknet.cpp on the C++ side. This
// gets the transport to the same point the C++ session expects before it
// can emit "raknet_connected". The connected-mode reliable layer and the
// Bedrock packet session are NOT implemented here yet; see docs/BRIDGE.md.

import (
	"bytes"
	crand "crypto/rand"
	"encoding/binary"
	"fmt"
	"net"
	"time"
)

// RakNet magic cookie (offline protocol).
var raknetMagic = []byte{
	0x00, 0xFF, 0xFF, 0x00, 0xFE, 0xFE, 0xFE, 0xFE,
	0xFD, 0xFD, 0xFD, 0xFD, 0x12, 0x34, 0x56, 0x78,
}

const (
	idUnconnectedPing         = 0x01
	idUnconnectedPong         = 0x1C
	idOpenConnectionRequest1  = 0x05
	idOpenConnectionReply1    = 0x06
	idOpenConnectionRequest2  = 0x07
	idOpenConnectionReply2    = 0x08
	raknetProtocolVersion     = 8 // OpenConnectionRequest1 protocol byte (Bedrock)
	raknetStepTimeout         = 3 * time.Second
)

func randomGUID() int64 {
	var b [8]byte
	if _, err := crand.Read(b[:]); err != nil {
		return time.Now().UnixNano()
	}
	return int64(binary.BigEndian.Uint64(b[:]))
}

func putI64(dst []byte, v int64) []byte {
	var b [8]byte
	binary.BigEndian.PutUint64(b[:], uint64(v))
	return append(dst, b[:]...)
}

func getI64(src []byte) int64 {
	return int64(binary.BigEndian.Uint64(src))
}

func magicMatches(pkt []byte, off int) bool {
	return len(pkt) >= off+16 && bytes.Equal(pkt[off:off+16], raknetMagic)
}

// offlinePing builds an Unconnected Ping packet.
func offlinePing(clientGUID int64) []byte {
	pkt := []byte{idUnconnectedPing}
	pkt = putI64(pkt, time.Now().UnixMilli())
	pkt = append(pkt, raknetMagic...)
	pkt = putI64(pkt, clientGUID)
	return pkt
}

// parsePong extracts (serverGUID, motd) from an Unconnected Pong.
func parsePong(pkt []byte) (int64, string, bool) {
	// id(1) | client time(8) | server guid(8) | magic(16) | name len(2) | name
	if len(pkt) < 1+8+8+16+2 || pkt[0] != idUnconnectedPong || !magicMatches(pkt, 17) {
		return 0, "", false
	}
	guid := getI64(pkt[9:17])
	nameLen := int(binary.BigEndian.Uint16(pkt[33:35]))
	motd := ""
	if 35+nameLen <= len(pkt) {
		motd = string(pkt[35 : 35+nameLen])
	}
	return guid, motd, true
}

// openConnectionRequest1 builds a padded OpenConnectionRequest1.
func openConnectionRequest1(mtu int) []byte {
	pkt := []byte{idOpenConnectionRequest1}
	pkt = append(pkt, raknetMagic...)
	pkt = append(pkt, raknetProtocolVersion)
	for len(pkt) < mtu {
		pkt = append(pkt, 0)
	}
	return pkt
}

// parseReply1 extracts the server GUID from OpenConnectionReply1.
func parseReply1(pkt []byte) (int64, bool) {
	// id(1) | magic(16) | server guid(8) | security byte(1) | mtu(2)
	if len(pkt) < 1+16+8+1+2 || pkt[0] != idOpenConnectionReply1 || !magicMatches(pkt, 1) {
		return 0, false
	}
	return getI64(pkt[17:25]), true
}

// openConnectionRequest2 builds an OpenConnectionRequest2. The IPv4
// address bytes are inverted, per the RakNet system-address encoding.
func openConnectionRequest2(ip4 net.IP, port, mtu int, clientGUID int64) []byte {
	pkt := []byte{idOpenConnectionRequest2}
	pkt = append(pkt, raknetMagic...)
	pkt = append(pkt, 4) // address family: IPv4 with port
	for _, b := range ip4 {
		pkt = append(pkt, ^b)
	}
	var tmp [2]byte
	binary.BigEndian.PutUint16(tmp[:], uint16(port))
	pkt = append(pkt, tmp[:]...)
	binary.BigEndian.PutUint16(tmp[:], uint16(mtu))
	pkt = append(pkt, tmp[:]...)
	pkt = putI64(pkt, clientGUID)
	return pkt
}

// parseReply2 reports whether the packet looks like OpenConnectionReply2.
func parseReply2(pkt []byte) bool {
	// id(1) | magic(16) | server guid(8) | client address(7) | mtu(2) | security(1)
	return len(pkt) >= 1+16+8+7+2+1 && pkt[0] == idOpenConnectionReply2 && magicMatches(pkt, 1)
}

// handshake performs the full offline handshake. On success it returns the
// connected UDP socket (ownership passes to the caller), the server GUID,
// and the MOTD advertised in the pong.
func handshake(host string, port, mtu int) (*net.UDPConn, int64, string, error) {
	raddr, err := net.ResolveUDPAddr("udp", fmt.Sprintf("%s:%d", host, port))
	if err != nil {
		return nil, 0, "", fmt.Errorf("resolve %s:%d: %w", host, port, err)
	}
	conn, err := net.DialUDP("udp", nil, raddr)
	if err != nil {
		return nil, 0, "", fmt.Errorf("dial udp: %w", err)
	}
	fail := func(err error) (*net.UDPConn, int64, string, error) {
		conn.Close()
		return nil, 0, "", err
	}
	guid := randomGUID()
	buf := make([]byte, 2048)

	// 1. Unconnected ping -> pong (retry a few times; UDP loss is normal).
	var serverGUID int64
	var motd string
	seen := false
	for attempt := 0; attempt < 3 && !seen; attempt++ {
		if _, err := conn.Write(offlinePing(guid)); err != nil {
			return fail(fmt.Errorf("send ping: %w", err))
		}
		conn.SetReadDeadline(time.Now().Add(raknetStepTimeout))
		n, err := conn.Read(buf)
		if err != nil {
			continue
		}
		serverGUID, motd, seen = parsePong(buf[:n])
	}
	if !seen {
		return fail(fmt.Errorf("no pong from %s:%d (unreachable or not a Bedrock server)", host, port))
	}

	// 2. OpenConnectionRequest1 -> Reply1.
	if _, err := conn.Write(openConnectionRequest1(mtu)); err != nil {
		return fail(fmt.Errorf("send request1: %w", err))
	}
	conn.SetReadDeadline(time.Now().Add(raknetStepTimeout))
	n, err := conn.Read(buf)
	if err != nil {
		return fail(fmt.Errorf("awaiting reply1: %w", err))
	}
	if _, ok := parseReply1(buf[:n]); !ok {
		return fail(fmt.Errorf("malformed OpenConnectionReply1 (%d bytes)", n))
	}

	// 3. OpenConnectionRequest2 -> Reply2.
	ip4 := raddr.IP.To4()
	if ip4 == nil {
		return fail(fmt.Errorf("server address %s is not IPv4 (IPv6 RakNet addresses are not supported yet)", host))
	}
	if _, err := conn.Write(openConnectionRequest2(ip4, raddr.Port, mtu, guid)); err != nil {
		return fail(fmt.Errorf("send request2: %w", err))
	}
	conn.SetReadDeadline(time.Now().Add(raknetStepTimeout))
	n, err = conn.Read(buf)
	if err != nil {
		return fail(fmt.Errorf("awaiting reply2: %w", err))
	}
	if !parseReply2(buf[:n]) {
		return fail(fmt.Errorf("malformed OpenConnectionReply2 (%d bytes)", n))
	}

	conn.SetDeadline(time.Time{}) // clear deadlines; caller drives reads
	return conn, serverGUID, motd, nil
}
