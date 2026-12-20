---
name: extra-hardened-modules
description: Design, split, or review C and C++ source modules using Linux subsystem boundaries and MySQL service contracts. Use for dependency direction, build selection, optional providers, ownership, and startup or shutdown changes.
---

# Manage source modules

Treat a module as a capability with a named owner, a caller-facing contract, and a way to build and test it. A directory, a build target, and a loadable provider can have different boundaries. Preserve the project's existing extension model.

Read [Linux and MySQL source patterns](references/source-patterns.md) when choosing between mechanisms or changing either upstream tree.

## Trace one real operation

Follow a call from its first external caller to the implementation and back through error handling and cleanup. Check the owning build file, configuration, public declarations, private includes, registration sites, tests, documentation, and reviewer map. For a review, cite paths and symbols for the edges you found.

Draw two short dependency lists when the distinction matters.

- **Build dependencies** identify the headers, generated files, object files, libraries, and feature predicates each target needs to compile and link.
- **Runtime dependencies** identify who supplies each operation, how a caller obtains it, when it becomes usable, and what keeps the provider alive.

For each proposed edge, identify which change would force the consumer to rebuild and which event would invalidate a live handle. Those answers determine where to place the interface and who owns the release operation.

## Choose the smallest boundary that works

| Observed need | Change | Check before accepting it |
|---|---|---|
| One owner, one caller, no independent lifetime | Keep helpers file-local or in a private header. | No additional exported name or installation step. |
| Several callers share a stable operation | Expose a narrow header or service contract. Keep representation and platform details private. | Compile an independent consumer with only the public include paths. |
| A feature can be omitted | Put selection in configuration and source membership in the build target. Define behavior when absent. | Link and exercise both supported configurations. |
| Providers vary by platform or deployment | Select at build time when possible. Use an existing registry or factory when callers must choose at runtime. | Test selection, a missing provider, and lifetime after selection. |
| Two modules depend on each other's internals | Move the smallest shared contract to the lower layer or invert one edge with a callback. | Neither side needs the other's private header. The callback has a shutdown rule. |

Split where ownership, lifetime, or change frequency differs. Keep the caller dependent on the contract. Concentrate provider selection and cross-module wiring at a composition point. Avoid creating a global utilities layer to hide a cycle.

## Specify what crosses the boundary

For each affected public operation, record the input domain, result and failure convention, ownership on success and failure, invalidation event, caller context, and synchronization rule. Include ABI and version negotiation only when the boundary survives independent builds or upgrades. Preserve the established error convention when adapting between C and C++.

Keep internal structures opaque across independently versioned boundaries. Check allocator pairing, callback lifetime, and whether exceptions can cross the boundary. For an existing API, inspect real callers before changing an error value, lock requirement, or ownership transfer.

## Make activation reversible

For resources acquired in stages, associate each successful acquisition with its release. Define the commit point after which callers can use the object. If the framework publishes metadata earlier, guard entry until the implementation is ready.

On partial initialization, release only acquired resources in reverse dependency order. On shutdown, stop admission, cancel or drain callbacks and work, synchronize with existing users, then release dependencies before freeing their backing state. Avoid waiting while holding a lock the draining work needs. Follow the host's unload and reference-count rules.

## Verify the changed edges

Choose the applicable rows. Record unsupported or untested configurations separately.

| Boundary | Evidence |
|---|---|
| Build selection | Clean build with the option enabled and disabled. Test built-in and loadable forms only where supported. |
| Public interface | Existing caller and a minimal consumer compile and link. Private includes stay private. |
| Provider failure | Missing dependency and partial initialization return the documented error and leave no published partial state. |
| Shutdown | An outstanding user completes or sees the documented refusal. Reinitialization succeeds if supported. |
| Compatibility | Old caller or fixture still works, or the migration and compatibility break are documented. |

For an implementation task, make the changes in the owning module and update its build selection, tests, and contract together. For a review, identify the failing edge, its consequence, and the smallest test that distinguishes the fix. Report the resulting dependency direction and any untested lifecycle transition.
