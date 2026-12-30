#include "engine/core/test/test.h"
#include "ui/json/json_value.h"
#include "ui/jsonui/json_ui.h"

#include <cmath>

using namespace obsidian::ui::json;

OBS_TEST(json_parse_scalars) {
    Value v;
    OBS_REQUIRE(Value::parse("null", v));
    OBS_CHECK(v.is_null());
    OBS_REQUIRE(Value::parse("true", v));
    OBS_CHECK(v.is_bool());
    OBS_CHECK_EQ(v.as_bool(), true);
    OBS_REQUIRE(Value::parse("false", v));
    OBS_CHECK_EQ(v.as_bool(), false);
    OBS_REQUIRE(Value::parse("42", v));
    OBS_CHECK(v.is_number());
    OBS_CHECK_EQ(v.as_number(), 42.0);
    OBS_REQUIRE(Value::parse("-17.5e2", v));
    OBS_CHECK_LT(std::abs(v.as_number() + 1750.0), 0.001);
    OBS_REQUIRE(Value::parse("\"hello\"", v));
    OBS_CHECK_EQ(v.as_string(), std::string("hello"));
}

OBS_TEST(json_parse_objects_and_arrays) {
    Value v;
    const std::string doc = R"({
        "name": "Steve",
        "health": 20.0,
        "inventory": ["dirt", "stone", "apple"],
        "flags": {"onFire": true, "invulnerable": false},
        "empty": []
    })";
    OBS_REQUIRE(Value::parse(doc, v));
    OBS_CHECK(v.is_object());
    OBS_CHECK_EQ(v.get_string("name"), std::string("Steve"));
    OBS_CHECK_EQ(v.get_number("health"), 20.0);
    OBS_CHECK_EQ(v.at("flags").get_bool("onFire"), true);
    OBS_REQUIRE(v.has("inventory"));
    OBS_CHECK_EQ(v.at("inventory").as_array().size(), 3u);
    OBS_CHECK_EQ(v.at("inventory").as_array()[1].as_string(), std::string("stone"));
    OBS_CHECK(v.at("flags").at("invulnerable").is_bool());
    OBS_CHECK_EQ(v.at("flags").at("invulnerable").as_bool(), false);
    OBS_CHECK(v.at("empty").as_array().empty());
}

OBS_TEST(json_parse_escapes_and_unicode) {
    Value v;
    OBS_REQUIRE(Value::parse(R"("line\nbreak\ttab \"quoted\" \\ slash")", v));
    OBS_CHECK_EQ(v.as_string(), std::string("line\nbreak\ttab \"quoted\" \\ slash"));
    OBS_REQUIRE(Value::parse(R"("\u0041\u00e9")", v));
    // 'A' + 'é' (U+00E9, two UTF-8 bytes).
    OBS_CHECK_EQ(v.as_string(), std::string("A\xc3\xa9"));
}

OBS_TEST(json_parse_rejects_malformed) {
    Value v;
    OBS_CHECK(!Value::parse("", v));          // empty
    OBS_CHECK(!Value::parse("{", v));        // unterminated
    OBS_CHECK(!Value::parse("{\"a\":}", v)); // missing value
    OBS_CHECK(!Value::parse("[1,]", v));     // trailing comma in array
    OBS_CHECK(!Value::parse("{\"a\":1,}", v)); // trailing comma in object
    OBS_CHECK(!Value::parse("{'a':1}", v));  // single quotes
    OBS_CHECK(!Value::parse("01", v));       // leading zero
    OBS_CHECK(!Value::parse("\"unterminated", v));
    OBS_CHECK(!Value::parse("[1 2]", v));    // missing comma
    OBS_CHECK(!Value::parse("{}{}", v));     // trailing garbage
    OBS_CHECK(!Value::parse("tru", v));      // bad literal
}

OBS_TEST(json_roundtrip_dump) {
    Value v;
    OBS_REQUIRE(Value::parse(R"({"a":[1,2,{"b":"x"}],"c":true,"d":null})", v));
    // Round-trip through dump/parse preserves the value.
    std::string text = v.dump();
    Value v2;
    OBS_REQUIRE(Value::parse(text, v2));
    OBS_REQUIRE(v2.has("a"));
    OBS_CHECK_EQ(v2.at("a").as_array().size(), 3u);
    OBS_CHECK_EQ(v2.at("a").as_array()[2].at("b").as_string(), std::string("x"));
    OBS_CHECK_EQ(v2.get_bool("c"), true);
    OBS_CHECK(v2.at("d").is_null());
}

OBS_TEST(json_dump_formats_numbers) {
    Value n = 20.0;
    OBS_CHECK_EQ(n.dump(), std::string("20"));
    Value f = 2.5;
    OBS_CHECK_EQ(f.dump(), std::string("2.5"));
    Value s = std::string("a\"b\\c");
    OBS_CHECK_EQ(s.dump(), std::string("\"a\\\"b\\\\c\""));
}

// =============================================================================
// JSON-UI
// =============================================================================
using namespace obsidian::ui::jsonui;

OBS_TEST(jsonui_load_panel_tree) {
    JsonScreen screen;
    const std::string def = R"({
        "name": "main_menu",
        "elements": [
            {"type": "panel", "name": "bg", "x": 0, "y": 0, "w": 1000, "h": 700,
             "color": "#203040ff"},
            {"type": "text", "name": "title", "x": 50, "y": 40, "w": 900, "h": 40,
             "text": "OBSIDIAN", "size": 32, "align": "center", "shadow": true},
            {"type": "button", "name": "play", "x": 400, "y": 120, "w": 200, "h": 60,
             "text": "Play Game", "on_click": "open_world"}
        ]
    })";
    OBS_REQUIRE(screen.load_text(def));
    OBS_CHECK(screen.valid());
    OBS_CHECK_EQ(screen.root().name, std::string("main_menu"));
    OBS_CHECK_EQ(screen.root().children.size(), 3u);

    Element* title = screen.find("title");
    OBS_REQUIRE(title != nullptr);
    OBS_CHECK_EQ((int)title->type, (int)ElementType::Text);
    OBS_CHECK_EQ(title->text.text, std::string("OBSIDIAN"));
    OBS_CHECK_EQ(title->text.align, 1); // center
    OBS_CHECK_EQ(title->text.shadow, true);

    Element* play = screen.find("play");
    OBS_REQUIRE(play != nullptr);
    OBS_CHECK_EQ((int)play->type, (int)ElementType::Button);
    OBS_CHECK_EQ(play->onClickAction, std::string("open_world"));
    OBS_CHECK_EQ(play->text.text, std::string("Play Game"));
}

OBS_TEST(jsonui_color_parsing) {
    JsonScreen screen;
    OBS_REQUIRE(screen.load_text(R"({"elements":[{"type":"panel","name":"p","x":0,"y":0,"w":10,"h":10,"color":4281549909}]})"));
    Element* p = screen.find("p");
    OBS_REQUIRE(p != nullptr);
    // 4281549909 = 0xFF334455 -> r=1.0, g=0x33/255, b=0x44/255, a=0x55/255
    OBS_CHECK_LT(std::abs(p->layout.color.r - 1.f), 0.001f);
    OBS_CHECK_LT(std::abs(p->layout.color.g - 51.f / 255.f), 0.001f);
    OBS_CHECK_LT(std::abs(p->layout.color.b - 68.f / 255.f), 0.001f);
    OBS_CHECK_LT(std::abs(p->layout.color.a - 85.f / 255.f), 0.001f);
    // Color::from_u32 round-trips.
    Color c = Color::from_u32(0x11223344u);
    OBS_CHECK_EQ(c.to_u32(), 0x11223344u);
}

OBS_TEST(jsonui_image_and_layout) {
    JsonScreen screen;
    OBS_REQUIRE(screen.load_text(R"({"elements":[{"type":"image","name":"icon","x":10,"y":20,"w":64,"h":64,"texture":"gui/icon","u":0.1,"v":0.2,"u2":0.5,"v2":0.8,"scale":2,"rotation":45}]})"));
    Element* icon = screen.find("icon");
    OBS_REQUIRE(icon != nullptr);
    OBS_CHECK_EQ((int)icon->type, (int)ElementType::Image);
    OBS_CHECK_EQ(icon->image.texture, std::string("gui/icon"));
    OBS_CHECK_LT(std::abs(icon->image.u0 - 0.1f), 0.001f);
    OBS_CHECK_LT(std::abs(icon->image.v0 - 0.2f), 0.001f);
    OBS_CHECK_LT(std::abs(icon->image.u1 - 0.5f), 0.001f);
    OBS_CHECK_LT(std::abs(icon->image.v1 - 0.8f), 0.001f);
    OBS_CHECK_LT(std::abs(icon->layout.scale - 2.f), 0.001f);
    OBS_CHECK_LT(std::abs(icon->layout.rotation - 45.f), 0.001f);
}

OBS_TEST(jsonui_nested_panels_and_hit_testing) {
    JsonScreen screen;
    const std::string def = R"({
        "elements": [
            {"type": "panel", "name": "outer", "x": 0, "y": 0, "w": 200, "h": 200,
             "elements": [
                {"type": "panel", "name": "inner", "x": 50, "y": 50, "w": 100, "h": 100},
                {"type": "text", "name": "label", "x": 60, "y": 60, "w": 40, "h": 20,
                 "text": "hi"}
             ]}
        ]
    })";
    OBS_REQUIRE(screen.load_text(def));
    Element* inner = screen.find("inner");
    OBS_REQUIRE(inner != nullptr);
    // Inner child coordinates are relative to outer's origin.
    OBS_CHECK_LT(std::abs(inner->layout.x - 50.f), 0.001f);
    OBS_CHECK_LT(std::abs(inner->layout.y - 50.f), 0.001f);

    // Hit tests: innermost/topmost element wins. Both inner (50..150) and
    // label (60..100 x 60..80) are children of outer; label comes later, so
    // it is drawn on top.
    const Element* hit = screen.hit(70, 70); // inside both -> label
    OBS_REQUIRE(hit != nullptr);
    OBS_CHECK_EQ(hit->name, std::string("label"));
    OBS_REQUIRE(screen.hit(55, 55) != nullptr);
    OBS_CHECK_EQ(screen.hit(55, 55)->name, std::string("inner"));
    OBS_REQUIRE(screen.hit(150, 150) != nullptr);
    OBS_CHECK_EQ(screen.hit(150, 150)->name, std::string("outer"));
    OBS_CHECK(screen.hit(300, 300) == nullptr);
    OBS_CHECK(screen.hit(-1, 0) == nullptr);
}

OBS_TEST(jsonui_invisible_elements_not_hit) {
    JsonScreen screen;
    OBS_REQUIRE(screen.load_text(R"({"elements":[{"type":"panel","name":"hidden","x":0,"y":0,"w":100,"h":100,"visible":false}]})"));
    OBS_CHECK(screen.hit(50, 50) == nullptr);
    Element* hidden = screen.find("hidden");
    OBS_REQUIRE(hidden != nullptr);
    OBS_CHECK_EQ(hidden->layout.visible, false);
    OBS_CHECK(hidden->hit_test(50, 50) == false);
}

OBS_TEST(jsonui_rejects_bad_definitions) {
    JsonScreen screen;
    OBS_CHECK(!screen.load_text("not json"));
    OBS_CHECK(!screen.load_text("[1,2,3]")); // top level must be object
    // Empty screen def (no elements key) parses as a bare panel root.
    OBS_CHECK(screen.load_text("{\"type\":\"panel\",\"name\":\"r\"}"));
    OBS_CHECK(screen.valid());
}
