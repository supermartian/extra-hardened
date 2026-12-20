# Linux and MySQL source patterns

Use these source paths to check a design against the target checkout. Upstream branches move. Record the local revision when a conclusion depends on a specific symbol, build option, or loader behavior.

## Linux subsystem example

Read the ext4 files in this order to separate ownership, selection, and linkage.

| Question | Source evidence | Transferable decision |
|---|---|---|
| Who reviews a change? | The ext4 entry in [MAINTAINERS](https://github.com/torvalds/linux/blob/master/MAINTAINERS) matches implementation and filesystem documentation paths. | Update the owner map when moving the implementation, tests, or public contract. |
| Which combinations are valid? | [fs/ext4/Kconfig](https://github.com/torvalds/linux/blob/master/fs/ext4/Kconfig) defines the filesystem option and subordinate features. | Put feature prerequisites where configurations are selected. |
| Which files change the resulting binary? | [fs/ext4/Makefile](https://github.com/torvalds/linux/blob/master/fs/ext4/Makefile) assembles the core object, gates optional objects, and selects a separate test object. | Keep target membership and optional test membership visible in the owning build file. |
| Which names cross subsystem boundaries? | [Symbol namespaces](https://docs.kernel.org/core-api/symbol-namespaces.html) group exports and identify required imports. | Review each new exported symbol and its actual consumers. Keep kernel exports separate from userspace ABI commitments. |

For a kernel patch, follow the parent directory's Kconfig inclusion and Kbuild descent all the way to the object. Inspect the resolved configuration. A built-in consumer cannot directly link to a provider available only as a loadable module. Use [Kconfig dependencies](https://docs.kernel.org/kbuild/kconfig-language.html) for prerequisites. A reverse dependency through `select` can bypass the selected symbol's constraints. Preserve [Kbuild link order](https://docs.kernel.org/kbuild/makefiles.html) where it controls initialization order.

For an ordinary C or C++ project, map the same decisions to its existing build system, target visibility, installed headers, and test targets. A new feature switch has a maintenance cost for every supported build combination.

## MySQL component example

Follow the greeting service through the [service definition](https://github.com/mysql/mysql-server/blob/trunk/components/example/example_services.h), [first provider](https://github.com/mysql/mysql-server/blob/trunk/components/example/example_component1.cc), [alternative provider](https://github.com/mysql/mysql-server/blob/trunk/components/example/example_component2.cc), and [consumer](https://github.com/mysql/mysql-server/blob/trunk/components/example/example_component3.cc). The consumer declares required greeting services and supplies a separate math implementation. Inspect the [component targets](https://github.com/mysql/mysql-server/blob/trunk/components/example/CMakeLists.txt) for source membership and test-only packaging.

| Boundary | What to inspect |
|---|---|
| Service definition | Operation signatures, result convention, types that cross the boundary, compatibility of existing providers. |
| Provider declaration | Which implementation supplies each service and which initialization state it needs. |
| Consumer declaration | Which required services the loader must resolve, and which the consumer acquires dynamically. |
| Registry and loader | Who owns each reference, how it is released, and what prevents premature unload. Verify the specific loader's ordering and rollback rules. |

MySQL separates [service contracts and implementations](https://dev.mysql.com/doc/dev/mysql-server/26.7.0/PAGE_COMPONENTS.html). The [dynamic loader](https://dev.mysql.com/doc/dev/mysql-server/9.7.4/PAGE_COMPONENTS_DYNAMIC_LOADER.html) can resolve declared dependencies, while explicit registry acquisition puts lifetime management in caller code. Check the target release before relying on those details.

An existing MySQL storage engine may instead use the [plugin build path](https://github.com/mysql/mysql-server/blob/trunk/storage/example/CMakeLists.txt). Keep changes on its existing extension path unless the task includes migration.

## Apply both models in this repository

The CLI selects the language and profile in `src/main.cpp`. The frontend creates the Clang callbacks in `src/frontend.cpp`. A new check that depends on declaration types belongs in the syntax tree traversal. A check that needs the original spacing belongs in `src/layout.cpp`. An include or macro check belongs in the preprocessor callbacks. All three report through `Reporter`.

For a new supplementary check, trace the rule ID through `src/rules.cpp`, the profile gate, the reporting site, `tests/test_extended.py`, and `RULES.md`. Verify that the default profile reports it, that `--no-extended` preserves MISRA findings, and that a shared cache cannot mix the two profiles. This path already has a build target and an ownership boundary. It needs no dynamic registry.
