#include "SchemaValidation.h"

#include "Json.h"
#include "Process.h"

#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iterator>

namespace DTE {

namespace {

// Temporary directory removed on destruction
class TempDir {
public:
    TempDir() {
        std::string tmpl = (std::filesystem::temp_directory_path() / "dte-schema-XXXXXX").string();
        if (::mkdtemp(tmpl.data())) path_ = tmpl;
    }
    ~TempDir() {
        std::error_code ec;
        if (!path_.empty()) std::filesystem::remove_all(path_, ec);
    }
    const std::filesystem::path& path() const { return path_; }

private:
    std::filesystem::path path_;
};

std::string schemaName(const std::string& id) {
    const auto slash = id.find_last_of('/');
    std::string name = slash == std::string::npos ? id : id.substr(slash + 1);
    if (!name.empty() && name.back() == '#') name.pop_back();
    return name;
}

ValidationIssue toIssue(const DeviceTree& tree, const json::Value& d) {
    ValidationIssue issue;
    issue.source = "dt-schema";
    issue.severity = d["level"].string() == "error" ? ValidationIssue::Severity::Error
                                                     : ValidationIssue::Severity::Warning;
    issue.path = d["node"].isString() && !d["node"].string().empty() ? d["node"].string() : "/";

    // property_path may start with child node names (e.g. a schema for the
    // root node complaining about memory@80000000)
    std::vector<std::string> props;
    for (const auto& p : d["property_path"].items()) {
        if (p.isString()) props.push_back(p.string());
    }
    while (!props.empty()) {
        const std::string child = (issue.path == "/" ? "/" : issue.path + "/") + props.front();
        if (!tree.findNodeByPath(child)) break;
        issue.path = child;
        props.erase(props.begin());
    }
    for (size_t i = 0; i < props.size(); ++i) issue.property += (i ? "/" : "") + props[i];

    // "anyOf"/"oneOf" failures explain themselves in `context`
    std::vector<std::string> alternatives;
    for (const auto& c : d["context"].items()) {
        if (c["message"].isString()) alternatives.push_back(c["message"].string());
    }
    if (alternatives.size() > 1) {
        issue.message = "one of these must be fixed: ";
        for (size_t i = 0; i < alternatives.size(); ++i) issue.message += (i ? "; " : "") + alternatives[i];
    } else {
        issue.message = d["message"].string();
    }
    if (d["schema"].isString()) issue.message += " (" + schemaName(d["schema"].string()) + ")";
    return issue;
}

bool fail(std::string* error, const std::string& msg) {
    if (error) *error = msg;
    return false;
}

} // namespace

bool runSchemaValidation(const DeviceTree& tree, const SchemaValidationOptions& options,
                         std::vector<ValidationIssue>& out, std::string* error) {
    out.clear();
    TempDir tmp;
    if (tmp.path().empty()) return fail(error, "cannot create a temporary directory");
    const auto dtb = tmp.path() / "tree.dtb";
    const auto report = tmp.path() / "diagnostics.json";
    if (!tree.saveToFile(dtb.string(), false, error)) return false;

    std::vector<std::string> argv{dtValidateExecutable()};
    if (options.unmatched) argv.push_back("-m");
    if (!options.schemaPath.empty()) argv.insert(argv.end(), {"-s", options.schemaPath});
    argv.insert(argv.end(), {"--json-output", report.string(), dtb.string()});

    auto r = runProcess(argv);
    if (!r.launched) {
        return fail(error, r.error + " (dt-validate comes with the Python dtschema package: "
                                     "`pip install dtschema`, or set DTE_DT_VALIDATE)");
    }
    if (!r.ok()) {
        std::string msg = r.stderrData.empty() ? r.stdoutData : r.stderrData;
        while (!msg.empty() && msg.back() == '\n') msg.pop_back();
        return fail(error, "dt-validate failed (exit " + std::to_string(r.exitCode) + ")" +
                               (msg.empty() ? "" : ": " + msg));
    }

    std::ifstream in(report);
    if (!in) return fail(error, "dt-validate wrote no diagnostics (is it too old for --json-output?)");
    const std::string text((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
    json::Value diagnostics;
    std::string parseError;
    if (!json::parse(text, diagnostics, &parseError)) {
        return fail(error, "cannot read dt-validate diagnostics: " + parseError);
    }
    for (const auto& d : diagnostics.items()) {
        out.push_back(toIssue(tree, d));
    }
    return true;
}

} // namespace DTE
