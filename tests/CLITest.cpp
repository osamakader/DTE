// End-to-end tests that run the dte-cli binary.

#include "Process.h"
#include "TestUtil.h"

#include <gtest/gtest.h>

#include <cstdlib>

#ifdef HAVE_NLOHMANN_JSON
#include <nlohmann/json.hpp>
#endif

using DTE::runProcess;
using DTE::test::TempDir;

namespace {

const std::string kData = TEST_DATA_DIR;

class CLITest : public ::testing::Test {
protected:
    void SetUp() override {
#ifndef DTC_PATH
        GTEST_SKIP() << "dtc not available";
#else
        ::setenv("DTE_DTC", DTC_PATH, 1);
#endif
    }
    void TearDown() override { ::unsetenv("DTE_DTC"); }

    DTE::ProcessResult cli(std::vector<std::string> args) {
        args.insert(args.begin(), DTE_CLI_PATH);
        return runProcess(args);
    }

    TempDir tmp_;
};

} // namespace

TEST_F(CLITest, PipedOutputHasNoColorsAndStatusGoesToStderr) {
    auto r = cli({"list", kData + "/board.dts"});
    ASSERT_EQ(r.exitCode, 0) << r.stderrData;
    EXPECT_EQ(r.stdoutData.find('\033'), std::string::npos);
    EXPECT_EQ(r.stderrData.find('\033'), std::string::npos);
    EXPECT_EQ(r.stdoutData.find("INFO:"), std::string::npos);
    EXPECT_NE(r.stderrData.find("INFO:"), std::string::npos);
    EXPECT_NE(r.stdoutData.find("clock-frequency = <0x47868c00>"), std::string::npos);
}

TEST_F(CLITest, DiffExitStatusFollowsDiffConvention) {
    const std::string dts = kData + "/board.dts";
    const std::string dtb = (tmp_.path() / "board.dtb").string();
    ASSERT_EQ(cli({"convert", dts, dtb}).exitCode, 0);

    EXPECT_EQ(cli({"diff", dts, dtb}).exitCode, 0);

    auto changed = tmp_.write("changed.dts", "/dts-v1/;\n/ { model = \"other\"; };\n");
    auto r = cli({"diff", dts, changed});
    EXPECT_EQ(r.exitCode, 1);
    EXPECT_NE(r.stdoutData.find("[MOD] /:model"), std::string::npos) << r.stdoutData;
    EXPECT_NE(r.stdoutData.find("+ \"other\""), std::string::npos) << r.stdoutData;

    EXPECT_EQ(cli({"diff", dts, "/nonexistent.dts"}).exitCode, 2);
}

TEST_F(CLITest, IncludeOptionInAnyPosition) {
    const std::string file = kData + "/needs-extra-include.dts";
    const std::string inc = kData + "/extra-include";

    auto without = cli({"list", file});
    EXPECT_NE(without.exitCode, 0);
    EXPECT_NE(without.stderrData.find("board-config.h"), std::string::npos) << without.stderrData;

    for (const auto& args : std::vector<std::vector<std::string>>{
             {"-I", inc, "list", file},
             {"list", file, "--include", inc},
             {"-I" + inc, "list", file},
             {"list", "--include=" + inc, file}}) {
        auto r = cli(args);
        EXPECT_EQ(r.exitCode, 0) << r.stderrData;
        EXPECT_NE(r.stdoutData.find("From Extra Include Path"), std::string::npos);
    }

    EXPECT_NE(cli({"list", file, "-I"}).exitCode, 0);
}

TEST_F(CLITest, ConvertDetectsInputByContent) {
    const std::string blob = (tmp_.path() / "firmware.bin").string();
    ASSERT_EQ(cli({"convert", kData + "/board.dts", (tmp_.path() / "b.dtb").string()}).exitCode, 0);
    std::filesystem::copy_file(tmp_.path() / "b.dtb", blob);

    const std::string out = (tmp_.path() / "back.dts").string();
    auto r = cli({"convert", blob, out});
    ASSERT_EQ(r.exitCode, 0) << r.stderrData;
    EXPECT_EQ(cli({"diff", kData + "/board.dts", out}).exitCode, 0);
}

TEST_F(CLITest, ConvertReportsDtcErrors) {
    auto bad = tmp_.write("bad.dts", "/dts-v1/;\n/ { a = <1; };\n");
    auto r = cli({"convert", bad, (tmp_.path() / "bad.dtb").string()});
    EXPECT_NE(r.exitCode, 0);
    EXPECT_NE(r.stderrData.find("bad.dts:2."), std::string::npos) << r.stderrData;
}

TEST_F(CLITest, ExportWritesParseableJson) {
    const std::string out = (tmp_.path() / "o.json").string();
    auto r = cli({"export", kData + "/board.dts", "json", out});
    ASSERT_EQ(r.exitCode, 0) << r.stderrData;
    std::ifstream in(out);
    std::string content((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
    EXPECT_NE(content.find("\"model\": \"ACME Widget Board\""), std::string::npos);
}

TEST_F(CLITest, LoadErrorsIncludeReason) {
    auto r = cli({"info", tmp_.write("x.txt", "nope")});
    EXPECT_NE(r.exitCode, 0);
    EXPECT_NE(r.stderrData.find("Unrecognized file format"), std::string::npos) << r.stderrData;
}

TEST_F(CLITest, ExportWritesDtsAndDtb) {
    const std::string dts = (tmp_.path() / "o.dts").string();
    const std::string dtb = (tmp_.path() / "o.dtb").string();
    ASSERT_EQ(cli({"export", kData + "/board.dts", "dts", dts}).exitCode, 0);
    ASSERT_EQ(cli({"export", kData + "/board.dts", "dtb", dtb}).exitCode, 0);
    EXPECT_EQ(cli({"diff", kData + "/board.dts", dts}).exitCode, 0);
    EXPECT_EQ(cli({"diff", kData + "/board.dts", dtb}).exitCode, 0);

    auto r = cli({"export", kData + "/board.dts", "xml", dts});
    EXPECT_NE(r.exitCode, 0);
    EXPECT_NE(r.stderrData.find("Unsupported format"), std::string::npos);
}

TEST_F(CLITest, ValidateReportsIssuesAndExitStatus) {
    auto clean = cli({"validate", kData + "/board.dts"});
    EXPECT_EQ(clean.exitCode, 0) << clean.stdoutData << clean.stderrData;
    EXPECT_NE(clean.stderrData.find("No problems found"), std::string::npos);

    auto warn = cli({"validate", tmp_.write("w.dts", "/dts-v1/;\n/ { compatible = \"a\"; model = \"m\"; "
                                                     "#address-cells = <1>; #size-cells = <1>; "
                                                     "dev@100 { reg = <0x200 0x10>; }; };\n")});
    EXPECT_EQ(warn.exitCode, 0); // warnings only
    EXPECT_NE(warn.stdoutData.find("warning: /dev@100: unit address '100' does not match the first reg address (0x200)"),
              std::string::npos) << warn.stdoutData;

    auto bad = cli({"validate", tmp_.write("e.dts", "/dts-v1/;\n/ { compatible = \"a\"; model = \"m\"; "
                                                    "#address-cells = <1>; #size-cells = <1>; "
                                                    "dev@100 { reg = <0x100>; status = \"on\"; }; };\n")});
    EXPECT_EQ(bad.exitCode, 1);
    EXPECT_NE(bad.stdoutData.find("error: /dev@100:reg: has 1 cells"), std::string::npos) << bad.stdoutData;
    EXPECT_NE(bad.stderrData.find("1 error(s), 1 warning(s)"), std::string::npos) << bad.stderrData;
}

// The GUI binary's headless modes must work without any display.
class GuiBinaryHeadlessTest : public CLITest {
protected:
    DTE::ProcessResult gui(std::vector<std::string> args) {
        std::vector<std::string> argv{"env", "-u", "DISPLAY", "-u", "WAYLAND_DISPLAY", "QT_QPA_PLATFORM=",
                                      DTE_GUI_PATH};
        argv.insert(argv.end(), args.begin(), args.end());
        return runProcess(argv);
    }
};

TEST_F(GuiBinaryHeadlessTest, CliModeForwardsToDteCli) {
    auto r = gui({"--cli", "list", kData + "/board.dts"});
    EXPECT_EQ(r.exitCode, 0) << r.stderrData;
    EXPECT_NE(r.stdoutData.find("compatible = \"acme,widget-board\", \"acme,widget\""), std::string::npos);

    EXPECT_EQ(gui({"--cli", "diff", kData + "/board.dts", "/nonexistent.dts"}).exitCode, 2);
}

TEST_F(GuiBinaryHeadlessTest, ExportAndValidate) {
    const std::string out = (tmp_.path() / "o.json").string();
    auto r = gui({"-f", kData + "/board.dts", "-e", "json", "-o", out});
    ASSERT_EQ(r.exitCode, 0) << r.stderrData;
    std::ifstream in(out);
    std::string content((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
    EXPECT_NE(content.find("\"model\": \"ACME Widget Board\""), std::string::npos);

    // Positional file and include paths
    const std::string dts = (tmp_.path() / "flat.dts").string();
    r = gui({"-I", kData + "/extra-include", kData + "/needs-extra-include.dts", "--export", "dts", "-o", dts});
    ASSERT_EQ(r.exitCode, 0) << r.stderrData;

    r = gui({kData + "/board.dts", "--validate"});
    EXPECT_EQ(r.exitCode, 0) << r.stderrData;
    EXPECT_NE(r.stderrData.find("No problems found"), std::string::npos);

    auto bad = tmp_.write("e.dts", "/dts-v1/;\n/ { dev@1 { reg = <1>; }; };\n");
    EXPECT_EQ(gui({"-f", bad, "--validate"}).exitCode, 1);
}

TEST_F(GuiBinaryHeadlessTest, ArgumentErrors) {
    auto r = gui({"-e", "json"});
    EXPECT_EQ(r.exitCode, 1);
    EXPECT_NE(r.stderrData.find("need a file"), std::string::npos) << r.stderrData;

    r = gui({"-f", kData + "/board.dts", "-e", "json"});
    EXPECT_EQ(r.exitCode, 1);
    EXPECT_NE(r.stderrData.find("needs an output file"), std::string::npos) << r.stderrData;

    // --version and --help must not need a display
    r = gui({"--version"});
    EXPECT_EQ(r.exitCode, 0) << r.stderrData;
    EXPECT_NE(r.stdoutData.find("Device Tree Explorer 1.0.0"), std::string::npos);
    r = gui({"--help"});
    EXPECT_EQ(r.exitCode, 0) << r.stderrData;
    EXPECT_NE(r.stdoutData.find("--cli <dte-cli arguments>"), std::string::npos) << r.stdoutData;
}

TEST_F(CLITest, RefsCommand) {
    const std::string file = kData + "/refs.dts";
    auto all = cli({"refs", file});
    ASSERT_EQ(all.exitCode, 0) << all.stderrData;
    EXPECT_NE(all.stdoutData.find("References (7):"), std::string::npos) << all.stdoutData;
    EXPECT_NE(all.stdoutData.find("/serial@4000:clocks -> /clock-controller@2000 <0x3>"), std::string::npos);

    auto one = cli({"refs", file, "/interrupt-controller@1000"});
    ASSERT_EQ(one.exitCode, 0);
    EXPECT_NE(one.stdoutData.find("is referenced by (2):\n  /:interrupt-parent\n  /serial@4000:interrupts-extended"),
              std::string::npos) << one.stdoutData;

    auto broken = cli({"refs", tmp_.write("b.dts", "/dts-v1/;\n/ { dev { clocks = <0x42 1>; }; };\n")});
    EXPECT_NE(broken.stdoutData.find("/dev:clocks -> (refers to phandle 0x42, which no node has)"), std::string::npos)
        << broken.stdoutData;

    EXPECT_EQ(cli({"refs", file, "/nope"}).exitCode, 1);
}

TEST_F(CLITest, OverlayCommand) {
    const std::string dir = kData + "/overlay";
    const std::string out = (tmp_.path() / "merged.dtb").string();
    auto r = cli({"overlay", dir + "/base.dts", out, dir + "/overlay.dtso"});
    ASSERT_EQ(r.exitCode, 0) << r.stderrData;
    EXPECT_NE(r.stderrData.find("Applied 1 overlay(s)"), std::string::npos) << r.stderrData;
    EXPECT_EQ(cli({"validate", out}).exitCode, 0);

#ifdef FDTOVERLAY_PATH
    // Same result as fdtoverlay on dtc -@ compiled inputs
    const auto base = (tmp_.path() / "base.dtb").string();
    const auto dtbo = (tmp_.path() / "overlay.dtbo").string();
    const auto ref = (tmp_.path() / "ref.dtb").string();
    ASSERT_TRUE(runProcess({DTC_PATH, "-q", "-@", "-O", "dtb", "-o", base, dir + "/base.dts"}).ok());
    ASSERT_TRUE(runProcess({DTC_PATH, "-q", "-@", "-O", "dtb", "-o", dtbo, dir + "/overlay.dtso"}).ok());
    ASSERT_TRUE(runProcess({FDTOVERLAY_PATH, "-i", base, "-o", ref, dtbo}).ok());
    const auto ours = (tmp_.path() / "ours.dtb").string();
    ASSERT_EQ(cli({"overlay", base, ours, dtbo}).exitCode, 0);
    auto d = cli({"diff", ref, ours});
    EXPECT_EQ(d.exitCode, 0) << d.stdoutData;
#endif

    auto bad = cli({"overlay", dir + "/base.dts", out, dir + "/base.dts"});
    EXPECT_EQ(bad.exitCode, 1);
    EXPECT_NE(bad.stderrData.find("is not an overlay"), std::string::npos);
    EXPECT_EQ(cli({"overlay", dir + "/base.dts", "out.json", dir + "/overlay.dtso"}).exitCode, 1);
}

TEST_F(CLITest, ReadsDeviceTreeDirectory) {
    // A minimal /proc/device-tree style directory
    const auto dir = tmp_.path() / "device-tree";
    std::filesystem::create_directories(dir / "cpus");
    std::ofstream(dir / "model", std::ios::binary) << "Live board" << '\0';
    std::ofstream(dir / "name", std::ios::binary) << '\0';
    std::ofstream(dir / "cpus" / "#size-cells", std::ios::binary).write("\0\0\0\0", 4);

    auto r = cli({"list", dir.string()});
    ASSERT_EQ(r.exitCode, 0) << r.stderrData;
    EXPECT_NE(r.stdoutData.find("model = \"Live board\""), std::string::npos) << r.stdoutData;
    EXPECT_NE(r.stdoutData.find("#size-cells = <0x0>"), std::string::npos);
    EXPECT_EQ(r.stdoutData.find("name ="), std::string::npos);

    const auto out = (tmp_.path() / "live.dts").string();
    EXPECT_EQ(cli({"export", dir.string(), "dts", out}).exitCode, 0);
}

TEST_F(CLITest, MemmapCommand) {
    auto r = cli({"memmap", kData + "/addresses.dts"});
    ASSERT_EQ(r.exitCode, 0) << r.stderrData;
    EXPECT_NE(r.stdoutData.find("Memory map (7 regions):"), std::string::npos) << r.stdoutData;
    EXPECT_NE(r.stdoutData.find("0x0000000120000100-0x000000012000011f  0x20"), std::string::npos) << r.stdoutData;
    EXPECT_NE(r.stdoutData.find("Not translated (2):"), std::string::npos);
    EXPECT_LT(r.stdoutData.find("/memory@80000000"), r.stdoutData.find("serial@1000")); // sorted by address

    auto o = cli({"memmap", tmp_.write("o.dts", "/dts-v1/;\n/ { #address-cells = <1>; #size-cells = <1>; "
                                                "a@1000 { reg = <0x1000 0x100>; }; b@1080 { reg = <0x1080 0x10>; }; };\n")});
    EXPECT_NE(o.stdoutData.find("/b@1080  overlaps /a@1000"), std::string::npos) << o.stdoutData;
    EXPECT_NE(o.stderrData.find("1 overlapping region(s)"), std::string::npos);
}

TEST_F(CLITest, IrqsCommand) {
    auto r = cli({"irqs", kData + "/interrupts.dts"});
    ASSERT_EQ(r.exitCode, 0) << r.stderrData;
    EXPECT_NE(r.stdoutData.find("/interrupt-controller@1000 (7):"), std::string::npos) << r.stdoutData;
    EXPECT_NE(r.stdoutData.find("SPI 50 (hwirq 82), level high via /nexus@4000  /nexus@4000/dev@1"), std::string::npos)
        << r.stdoutData;
    EXPECT_NE(r.stdoutData.find("/dual@3100 [rx]"), std::string::npos);
    EXPECT_NE(r.stderrData.find("9 interrupt(s) on 2 controller(s)"), std::string::npos) << r.stderrData;

    auto s = cli({"irqs", tmp_.write("s.dts", "/dts-v1/;\n/ { intc: intc { interrupt-controller; "
                                              "#interrupt-cells = <2>; }; a { interrupt-parent = <&intc>; "
                                              "interrupts = <5 4>; }; b { interrupt-parent = <&intc>; "
                                              "interrupts = <5 8>; }; c { interrupts = <1>; }; };\n")});
    EXPECT_NE(s.stdoutData.find("/b  shared with /a"), std::string::npos) << s.stdoutData;
    EXPECT_NE(s.stdoutData.find("Unresolved (1):"), std::string::npos) << s.stdoutData;
}

TEST_F(CLITest, GetCommand) {
    const std::string file = kData + "/board.dts";
    auto v = cli({"get", file, "/", "model"});
    EXPECT_EQ(v.exitCode, 0);
    EXPECT_EQ(v.stdoutData, "\"ACME Widget Board\"\n");
    EXPECT_EQ(v.stderrData, ""); // quiet, for scripts

    // Aliases work as paths
    EXPECT_EQ(cli({"get", file, "serial0", "status"}).stdoutData, "\"okay\"\n");
    EXPECT_EQ(cli({"get", file, "/cpus/cpu@0", "reg"}).stdoutData, "<0x0>\n");
    EXPECT_EQ(cli({"get", file, "/soc/interrupt-controller@1000", "interrupt-controller"}).stdoutData, "\n");

    auto node = cli({"get", file, "/cpus"});
    EXPECT_EQ(node.stdoutData, "#address-cells = <0x1>;\n#size-cells = <0x0>;\ncpu@0/\ncpu@1/\n");

    EXPECT_EQ(cli({"get", file, "/nope"}).exitCode, 1);
    auto missing = cli({"get", file, "/", "nope"});
    EXPECT_EQ(missing.exitCode, 1);
    EXPECT_NE(missing.stderrData.find("Property not found: /:nope"), std::string::npos);
}

TEST_F(CLITest, GetJson) {
    const std::string file = kData + "/board.dts";
    auto r = cli({"--json", "get", file, "/", "compatible"});
    ASSERT_EQ(r.exitCode, 0);
    EXPECT_EQ(r.stdoutData,
              "{\"path\": \"/\", \"property\": \"compatible\", \"value\": [\"acme,widget-board\", \"acme,widget\"]}\n");
    auto n = cli({"get", "--json", file, "/cpus/cpu@0"});
    EXPECT_EQ(n.stdoutData, "{\"path\": \"/cpus/cpu@0\", \"properties\": {\"device_type\": \"cpu\", "
                            "\"compatible\": \"arm,cortex-a53\", \"reg\": [0], \"clock-frequency\": [1200000000]}, "
                            "\"children\": []}\n");

    auto unsupported = cli({"--json", "list", file});
    EXPECT_EQ(unsupported.exitCode, 1);
    EXPECT_NE(unsupported.stderrData.find("--json is not supported by 'list'"), std::string::npos);
}

#ifdef HAVE_NLOHMANN_JSON
TEST_F(CLITest, JsonOutputs) {
    using nlohmann::json;
    auto parse = [&](std::vector<std::string> args, int expectedExit = 0) {
        args.insert(args.begin(), "--json");
        auto r = cli(args);
        EXPECT_EQ(r.exitCode, expectedExit) << r.stderrData;
        return json::parse(r.stdoutData);
    };

    auto info = parse({"info", kData + "/board.dts"});
    EXPECT_EQ(info["nodes"], 11);
    EXPECT_EQ(info["memory_reservations"], 2);

    auto valid = parse({"validate", kData + "/addresses.dts"});
    EXPECT_EQ(valid["valid"], true);
    EXPECT_EQ(valid["warnings"], 1);
    EXPECT_EQ(valid["issues"][0]["path"], "/soc@100000000/bridge@20000000/stray@200000");
    EXPECT_EQ(valid["issues"][0]["property"], "reg");
    auto invalid = parse({"validate", tmp_.write("e.dts", "/dts-v1/;\n/ { dev { reg = <1>; }; };\n")}, 1);
    EXPECT_EQ(invalid["valid"], false);

    auto refs = parse({"refs", kData + "/refs.dts", "/interrupt-controller@1000"});
    ASSERT_EQ(refs["referenced_by"].size(), 2u);
    EXPECT_EQ(refs["referenced_by"][1]["source"], "/serial@4000");
    EXPECT_EQ(refs["referenced_by"][1]["args"], (json{0, 33, 4}));
    EXPECT_TRUE(refs["referenced_by"][1]["problem"].is_null());

    auto memmap = parse({"memmap", kData + "/addresses.dts"});
    ASSERT_EQ(memmap["regions"].size(), 7u);
    EXPECT_EQ(memmap["regions"][4]["start"], 0x120000100ULL);
    EXPECT_EQ(memmap["regions"][4]["path"], "/soc@100000000/bridge@20000000/timer@100");
    EXPECT_EQ(memmap["untranslated"].size(), 2u);

    auto irqs = parse({"irqs", kData + "/interrupts.dts"});
    const auto& gic = irqs["controllers"]["/interrupt-controller@1000"];
    ASSERT_EQ(gic.size(), 7u);
    EXPECT_EQ(gic[1]["user"], "/serial@3000");
    EXPECT_EQ(gic[1]["specifier"], (json{0, 33, 4}));
    EXPECT_EQ(gic[1]["description"], "SPI 33 (hwirq 65), level high");

    auto same = parse({"diff", kData + "/board.dts", kData + "/board.dts"});
    EXPECT_EQ(same["diff"]["total_changes"], 0);
    auto changed = parse({"diff", kData + "/board.dts", kData + "/refs.dts"}, 1);
    EXPECT_GT(changed["diff"]["total_changes"], 0);
}

TEST_F(CLITest, JsonOverlapsAndSharedLines) {
    using nlohmann::json;
    auto o = cli({"--json", "memmap", tmp_.write("o.dts", "/dts-v1/;\n/ { #address-cells = <1>; #size-cells = <1>; "
                                                          "a@1000 { reg = <0x1000 0x100>; }; b@1080 { reg = <0x1080 0x10>; }; };\n")});
    auto m = json::parse(o.stdoutData);
    EXPECT_TRUE(m["regions"][0]["overlaps"].is_null());
    EXPECT_EQ(m["regions"][1]["overlaps"], "/a@1000");

    auto s = cli({"--json", "irqs", tmp_.write("s.dts", "/dts-v1/;\n/ { intc: intc { interrupt-controller; "
                                                        "#interrupt-cells = <2>; }; a { interrupt-parent = <&intc>; "
                                                        "interrupts = <5 4>; }; b { interrupt-parent = <&intc>; "
                                                        "interrupts = <5 8>; }; };\n")});
    auto i = json::parse(s.stdoutData);
    EXPECT_EQ(i["controllers"]["/intc"][1]["shared_with"], "/a");
}
#endif

TEST_F(CLITest, DiffWritesOverlay) {
    const auto base = tmp_.write("base.dts", "/dts-v1/;\n/ { model = \"A\"; soc { }; };\n");
    const auto target = tmp_.write("target.dts", "/dts-v1/;\n/ { model = \"B\"; soc { dev { status = \"okay\"; }; }; };\n");
    const auto overlay = (tmp_.path() / "changes.dtso").string();
    auto r = cli({"diff", base, target, "--overlay", overlay});
    EXPECT_EQ(r.exitCode, 1); // the trees differ
    EXPECT_NE(r.stderrData.find("Wrote overlay"), std::string::npos) << r.stderrData;

    const auto applied = (tmp_.path() / "applied.dts").string();
    ASSERT_EQ(cli({"overlay", base, applied, overlay}).exitCode, 0);
    EXPECT_EQ(cli({"diff", applied, target}).exitCode, 0); // overlay reproduces the target

    const auto removal = tmp_.write("removal.dts", "/dts-v1/;\n/ { soc { }; };\n");
    auto w = cli({"diff", base, removal, "--overlay=" + overlay});
    EXPECT_NE(w.stderrData.find("/:model was removed; overlays cannot delete properties"), std::string::npos)
        << w.stderrData;
}

TEST_F(CLITest, ValidateWithDtSchema) {
    // Stand-in dt-validate reporting one error
    const auto script = tmp_.path() / "dt-validate";
    std::ofstream(script) << "#!/bin/sh\n"
                             "echo \"$@\" > \"$(dirname \"$0\")/args.txt\"\n"
                             "out=; prev=; for a in \"$@\"; do [ \"$prev\" = --json-output ] && out=$a; prev=$a; done\n"
                             "echo '[{\"level\": \"error\", \"node\": \"/\", \"property_path\": [], "
                             "\"schema\": \"http://devicetree.org/schemas/root-node.yaml\", "
                             "\"message\": \"bad root\"}]' > \"$out\"\n";
    std::filesystem::permissions(script, std::filesystem::perms::owner_all);
    ::setenv("DTE_DT_VALIDATE", script.c_str(), 1);

    auto r = cli({"validate", kData + "/board.dts", "--schemas", "/k/bindings", "--unmatched"});
    EXPECT_EQ(r.exitCode, 1);
    EXPECT_NE(r.stdoutData.find("error: /: bad root (root-node.yaml) [dt-schema]"), std::string::npos) << r.stdoutData;
    std::ifstream argsFile(tmp_.path() / "args.txt");
    std::string args((std::istreambuf_iterator<char>(argsFile)), std::istreambuf_iterator<char>());
    EXPECT_EQ(args.rfind("-m -s /k/bindings --json-output", 0), 0u) << args;

    auto j = cli({"--json", "validate", kData + "/board.dts", "--dt-schema"});
    EXPECT_NE(j.stdoutData.find("\"source\": \"dt-schema\""), std::string::npos) << j.stdoutData;

    // Without --dt-schema the tool is not run
    EXPECT_EQ(cli({"validate", kData + "/board.dts"}).exitCode, 0);

    ::setenv("DTE_DT_VALIDATE", "/nonexistent/dt-validate", 1);
    auto missing = cli({"validate", kData + "/board.dts", "--dt-schema"});
    EXPECT_EQ(missing.exitCode, 2);
    EXPECT_NE(missing.stderrData.find("pip install dtschema"), std::string::npos);
    ::unsetenv("DTE_DT_VALIDATE");
}
