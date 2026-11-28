#include "test.h"

#include "util/json.h"

using namespace aum;

TEST_CASE("json: parse scalars and nesting") {
    auto v = json::parse(R"( {"a": 1, "b": [true, false, null], "c": {"d": -2.5e2, "e": "x"}} )");
    REQUIRE(v.has_value());
    CHECK((*v)["a"].asNumber() == 1);
    CHECK((*v)["b"][0].asBool() == true);
    CHECK((*v)["b"][1].asBool(true) == false);
    CHECK((*v)["b"][2].isNull());
    CHECK((*v)["c"]["d"].asNumber() == -250);
    CHECK((*v)["c"]["e"].asString() == "x");
    CHECK((*v)["missing"]["deeper"][3].isNull());
    CHECK((*v)["b"]["notobject"].isNull());
}

TEST_CASE("json: string escapes and unicode") {
    auto v = json::parse(R"(["a\"b\\c\/\n\t", "\u0041\u00e9\u1ea1", "\ud83d\ude00", "Tiếng Việt"])");
    REQUIRE(v.has_value());
    CHECK((*v)[0].asString() == "a\"b\\c/\n\t");
    CHECK((*v)[1].asString() == "A\xC3\xA9\xE1\xBA\xA1");
    CHECK((*v)[2].asString() == "\xF0\x9F\x98\x80");
    CHECK((*v)[3].asString() == "Tiếng Việt");
}

TEST_CASE("json: large integers keep precision") {
    auto v = json::parse(R"({"ms": 1795860000000, "s": 1795854778})");
    REQUIRE(v.has_value());
    CHECK((*v)["ms"].getInt() == 1795860000000LL);
    CHECK((*v)["s"].getInt() == 1795854778LL);
}

TEST_CASE("json: malformed input returns error, never throws") {
    const char* bad[] = {"", "{", "[1,]", "{\"a\" 1}", "tru", "\"unterminated", "{\"a\":1} x", "01x", "\"\\ud800\"",
                         "[\"\x01\"]", "-", "1.", "1e"};
    for (const char* s : bad) {
        auto v = json::parse(s);
        CHECK(!v.has_value());
        if (!v) {
            CHECK(v.error().code == ErrorCode::Parse);
        }
    }
}

TEST_CASE("json: deep nesting is bounded") {
    std::string s(1000, '[');
    s += std::string(1000, ']');
    CHECK(!json::parse(s).has_value());
}

TEST_CASE("json: dump round trip") {
    auto v = json::Value::object();
    v.set("n", 42).set("f", 1.5).set("s", "q\"\n").set("b", false).set("z", json::Value());
    auto arr = json::Value::array();
    arr.push(1).push("two");
    v.set("arr", arr);
    auto text = json::dump(v);
    CHECK(text == R"({"n":42,"f":1.5,"s":"q\"\n","b":false,"z":null,"arr":[1,"two"]})");
    auto back = json::parse(json::dump(v, 2));
    REQUIRE(back.has_value());
    CHECK(json::dump(*back) == text);
}

TEST_CASE("json: set overwrites existing key, keeps order") {
    auto v = json::Value::object();
    v.set("a", 1).set("b", 2).set("a", 3);
    CHECK(json::dump(v) == R"({"a":3,"b":2})");
}

TEST_CASE("json: UTF-8 BOM is skipped") {
    auto v = json::parse("\xEF\xBB\xBF{\"a\":1}");
    REQUIRE(v.has_value());
    CHECK((*v)["a"].asNumber() == 1);
}
