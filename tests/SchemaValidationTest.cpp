#include "SchemaValidation.h"
#include "TestUtil.h"

#include <gtest/gtest.h>

#include <algorithm>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iterator>

namespace fs = std::filesystem;
using namespace DTE;
using DTE::test::TempDir;

namespace {

std::shared_ptr<DeviceTreeNode> node(const std::string& name) {
    return std::make_shared<DeviceTreeNode>(name);
}

DeviceTree sampleTree() {
    DeviceTree t;
    t.getRoot()->addChild(node("memory@80000000"));
    t.getRoot()->addChild(node("chosen"));
    t.getRoot()->addChild(node("serial@1000"));
    return t;
}

std::vector<std::string> describe(const std::vector<ValidationIssue>& issues) {
    std::vector<std::string> out;
    for (const auto& i : issues) out.push_back(i.toString() + " [" + i.source + "]");
    return out;
}

// A stand-in for dt-validate: records its arguments and writes canned
// diagnostics to the --json-output file.
class FakeDtValidate : public ::testing::Test {
protected:
    void SetUp() override {
        script_ = tmp_.path() / "dt-validate";
        std::ofstream(script_) << "#!/bin/sh\n"
                                  "dir=$(dirname \"$0\")\n"
                                  "echo \"$@\" > \"$dir/args.txt\"\n"
                                  "[ -f \"$dir/exit.txt\" ] && { cat \"$dir/stderr.txt\" >&2; exit $(cat \"$dir/exit.txt\"); }\n"
                                  "out=; prev=\n"
                                  "for a in \"$@\"; do [ \"$prev\" = --json-output ] && out=$a; prev=$a; done\n"
                                  "[ -f \"$dir/canned.json\" ] && cp \"$dir/canned.json\" \"$out\"\n"
                                  "exit 0\n";
        fs::permissions(script_, fs::perms::owner_all);
        ::setenv("DTE_DT_VALIDATE", script_.c_str(), 1);
    }
    void TearDown() override { ::unsetenv("DTE_DT_VALIDATE"); }

    void canned(const std::string& json) { std::ofstream(tmp_.path() / "canned.json") << json; }
    std::string args() {
        std::ifstream in(tmp_.path() / "args.txt");
        return std::string((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
    }

    TempDir tmp_;
    fs::path script_;
};

} // namespace

TEST_F(FakeDtValidate, MapsDiagnosticsToIssues) {
    canned(R"([
      {"type": "validation", "level": "error", "node": "/", "property_path": ["memory@80000000"],
       "schema": "http://devicetree.org/schemas/root-node.yaml",
       "message": "{'device_type': ['memory']} is not valid under any of the given schemas",
       "context": [{"message": "'reg' is a required property"}, {"message": "'ranges' is a required property"}]},
      {"type": "validation", "level": "error", "node": "/", "property_path": [],
       "schema": "http://devicetree.org/schemas/root-node.yaml#", "message": "'model' is a required property"},
      {"type": "validation", "level": "error", "node": "/chosen", "property_path": ["bootargs"],
       "schema": "http://devicetree.org/schemas/chosen.yaml", "message": "1 is not of type 'array'"},
      {"type": "unmatched", "level": "warning", "node": "/serial@1000", "property_path": null, "schema": null,
       "message": "failed to match any schema with compatible: ['ns16550a']"}
    ])");
    std::vector<ValidationIssue> issues;
    std::string error;
    ASSERT_TRUE(runSchemaValidation(sampleTree(), {}, issues, &error)) << error;
    EXPECT_EQ(describe(issues), (std::vector<std::string>{
                                    "error: /memory@80000000: one of these must be fixed: 'reg' is a required "
                                    "property; 'ranges' is a required property (root-node.yaml) [dt-schema]",
                                    "error: /: 'model' is a required property (root-node.yaml) [dt-schema]",
                                    "error: /chosen:bootargs: 1 is not of type 'array' (chosen.yaml) [dt-schema]",
                                    "warning: /serial@1000: failed to match any schema with compatible: "
                                    "['ns16550a'] [dt-schema]",
                                }));
}

TEST_F(FakeDtValidate, PassesOptions) {
    canned("[]");
    std::vector<ValidationIssue> issues;
    SchemaValidationOptions options;
    options.schemaPath = "/kernel/Documentation/devicetree/bindings";
    options.unmatched = true;
    ASSERT_TRUE(runSchemaValidation(sampleTree(), options, issues));
    EXPECT_TRUE(issues.empty());
    const std::string a = args();
    EXPECT_EQ(a.rfind("-m -s /kernel/Documentation/devicetree/bindings --json-output ", 0), 0u) << a;
    EXPECT_NE(a.find("tree.dtb"), std::string::npos) << a;
}

TEST_F(FakeDtValidate, ReportsToolFailures) {
    std::vector<ValidationIssue> issues;
    std::string error;

    // No diagnostics written
    EXPECT_FALSE(runSchemaValidation(sampleTree(), {}, issues, &error));
    EXPECT_NE(error.find("wrote no diagnostics"), std::string::npos) << error;

    canned("[{");
    EXPECT_FALSE(runSchemaValidation(sampleTree(), {}, issues, &error));
    EXPECT_NE(error.find("cannot read dt-validate diagnostics"), std::string::npos) << error;

    std::ofstream(tmp_.path() / "exit.txt") << "2";
    std::ofstream(tmp_.path() / "stderr.txt") << "schema error: bad path\n";
    EXPECT_FALSE(runSchemaValidation(sampleTree(), {}, issues, &error));
    EXPECT_EQ(error, "dt-validate failed (exit 2): schema error: bad path");
}

TEST(SchemaValidation, MissingToolExplainsHowToInstall) {
    ::setenv("DTE_DT_VALIDATE", "/nonexistent/dt-validate", 1);
    std::vector<ValidationIssue> issues;
    std::string error;
    EXPECT_FALSE(runSchemaValidation(sampleTree(), {}, issues, &error));
    EXPECT_NE(error.find("pip install dtschema"), std::string::npos) << error;
    ::unsetenv("DTE_DT_VALIDATE");
}

#if defined(DT_VALIDATE_PATH) && defined(DTC_PATH)
// The real tool with dtschema's core schemas
TEST(SchemaValidation, RealDtValidate) {
    ::setenv("DTE_DT_VALIDATE", DT_VALIDATE_PATH, 1);
    ::setenv("DTE_DTC", DTC_PATH, 1);
    TempDir tmp;
    DeviceTree tree;
    ASSERT_TRUE(tree.loadFromFile(tmp.write("bad.dts", R"(/dts-v1/;
/ {
	#address-cells = <1>;
	#size-cells = <1>;
	compatible = "acme,bad";
	memory@80000000 { device_type = "memory"; };
	serial@1000 { compatible = "ns16550a"; reg = <0x1000 0x100>; };
};
)"))) << tree.getLoadError();

    std::vector<ValidationIssue> issues;
    std::string error;
    SchemaValidationOptions options;
    options.unmatched = true;
    ASSERT_TRUE(runSchemaValidation(tree, options, issues, &error)) << error;
    const auto found = describe(issues);
    auto has = [&](const std::string& s) { return std::find(found.begin(), found.end(), s) != found.end(); };
    EXPECT_TRUE(has("error: /: 'model' is a required property (root-node.yaml) [dt-schema]"))
        << ::testing::PrintToString(found);
    EXPECT_TRUE(has("error: /memory@80000000: 'reg' is a required property (memory.yaml) [dt-schema]"))
        << ::testing::PrintToString(found);
    EXPECT_TRUE(has("warning: /serial@1000: failed to match any schema with compatible: ['ns16550a'] [dt-schema]"))
        << ::testing::PrintToString(found);
    ::unsetenv("DTE_DT_VALIDATE");
    ::unsetenv("DTE_DTC");
}
#endif
