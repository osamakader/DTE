#include "DeviceTree.h"
#include "Json.h"

#include <gtest/gtest.h>

using namespace DTE;

TEST(Json, ParsesAllValueTypes) {
    json::Value v;
    std::string error;
    ASSERT_TRUE(json::parse(R"( {"s": "a\"b\\c\n\u00e9\ud83d\ude00", "n": -12.5e1, "t": true, "f": false,
                                 "z": null, "a": [1, [], {}], "o": {"k": "v"}} )", v, &error)) << error;
    EXPECT_TRUE(v.isObject());
    EXPECT_EQ(v["s"].string(), "a\"b\\c\n\xc3\xa9\xf0\x9f\x98\x80");
    EXPECT_EQ(v["n"].number(), -125);
    EXPECT_TRUE(v["t"].boolean());
    EXPECT_FALSE(v["f"].boolean());
    EXPECT_TRUE(v["z"].isNull());
    ASSERT_EQ(v["a"].items().size(), 3u);
    EXPECT_TRUE(v["a"].items()[1].isArray());
    EXPECT_EQ(v["o"]["k"].string(), "v");
    EXPECT_TRUE(v["missing"].isNull());
    EXPECT_TRUE(v["s"]["not-an-object"].isNull());
}

TEST(Json, RejectsMalformedInput) {
    json::Value v;
    std::string error;
    for (const char* bad : {"", "{", "[1,]", "{\"a\" 1}", "\"open", "tru", "[1] x", "{\"a\":\"\\q\"}"}) {
        EXPECT_FALSE(json::parse(bad, v, &error)) << bad;
        EXPECT_FALSE(error.empty());
    }
    EXPECT_FALSE(json::parse(std::string(1000, '['), v, &error));
    EXPECT_NE(error.find("too deep"), std::string::npos);
}

TEST(Json, ReadsOurOwnExport) {
    DeviceTree t;
    t.getRoot()->addProperty(DeviceTreeProperty("model", std::string("q\"uote")));
    t.getRoot()->addProperty(DeviceTreeProperty("reg", std::vector<uint32_t>{1, 2}));
    json::Value v;
    ASSERT_TRUE(json::parse(t.exportAsJSON(), v));
    const auto& props = v["device-tree"]["root-node"]["properties"];
    EXPECT_EQ(props["model"].string(), "q\"uote");
    EXPECT_EQ(props["reg"].items()[1].number(), 2);
}
