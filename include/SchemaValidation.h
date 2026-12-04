#ifndef DTE_SCHEMAVALIDATION_H
#define DTE_SCHEMAVALIDATION_H

// Validation against devicetree binding schemas with dt-validate (from the
// Python `dtschema` package, `pip install dtschema`). dtschema ships the
// core schemas (root node, cpus, memory, chosen, ...); the Linux kernel's
// Documentation/devicetree/bindings can be added with `schemaPath`.

#include "DeviceTree.h"

#include <string>
#include <vector>

namespace DTE {

struct SchemaValidationOptions {
    // Binding schemas: a directory of YAML schemas (e.g. the kernel's
    // Documentation/devicetree/bindings; slow, processed on every run) or a
    // file preprocessed with `dt-mk-schema -j DIR > schemas.json`. Empty:
    // only dtschema's own core schemas.
    std::string schemaPath;
    // Also report compatibles that no schema covers (dt-validate -m)
    bool unmatched = false;
};

// Runs dt-validate on the tree and returns its findings as issues with
// source "dt-schema": node path, property (a leading child node in the
// tool's property path is folded into the node path), message with the
// schema file name. Returns false and sets `error` if dt-validate cannot
// be run or fails.
bool runSchemaValidation(const DeviceTree& tree, const SchemaValidationOptions& options,
                         std::vector<ValidationIssue>& out, std::string* error = nullptr);

} // namespace DTE

#endif // DTE_SCHEMAVALIDATION_H
