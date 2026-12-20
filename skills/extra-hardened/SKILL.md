---
name: extra-hardened
description: Coordinate C and C++ hardening across source module design, Linux-style documentation, extra-harden-lint, and AddressSanitizer. Use for an end-to-end implementation, review, or verification pass that spans these concerns.
---

# Extra Hardened

Start with the requested outcome and the code path it affects. Identify the target revision, build configurations, caller, provider, and tests. Preserve a requested review or scan as read-only with respect to project sources. For implementation work, make the scoped change and verify it.

Read the linked guide for each applicable part. For a full hardening pass, account for all four areas. For a narrow request, use only the relevant guides.

| When the task involves | Guide | Evidence to carry forward |
|---|---|---|
| A source boundary, optional feature, dependency, or lifecycle | [Module management](../extra-hardened-modules/SKILL.md) | Owner, public contract, build and runtime edges, failure and teardown behavior |
| A caller-visible change, interface, option, or guide | [Linux-style documentation](../extra-hardened-docs/SKILL.md) | Authoritative location, reader-visible contract, checked examples and links |
| Static checks, changed source, or header consumers | [Lint](../extra-hardened-lint/SKILL.md) | Compiler configurations, complete or partial analysis, findings and baseline |
| Executable C or C++ paths, especially ownership or bounds changes | [AddressSanitizer](../extra-hardened-asan/SKILL.md) | Instrumented target, executed tests, first failing stack or observed result |

## Connect the work

1. **Trace the boundary.** Identify the operation that changes, who owns each resource, and which error or shutdown path can break that contract. Select the smallest relevant build matrix. Capture pre-change behavior and diagnostics when a comparison matters.
2. **Make the contract testable.** Tie each changed promise to an observable result. Use an ordinary success case and the relevant failure or lifetime transition. For a changed public header, include its actual consumers. For an optional provider, include the supported absent configuration.
3. **Implement and document.** Keep the dependency direction explicit. Update the public contract at its source, then link the appropriate user or subsystem guide to it. Run the ordinary tests before interpreting sanitizer-specific behavior.
4. **Verify independently.** Lint the affected translation units with the requested profile. Run the instrumented executable on the affected paths in a separate build. A parsing failure leaves a static coverage gap. A missing runtime or an unexecuted test leaves a runtime gap. Continue the checks that are still possible.
5. **Close each finding.** Relate it to the relevant owner and violated contract. If a fix is in scope, rerun its failing case, the affected tests, and the original check. Compare like configurations. Never infer a new regression from a total without a baseline.

## Apply it to extra-harden-lint

From this project's root, `make test` exercises the ordinary CLI, `make lint` checks the implementation, and `make asan-test` runs the suite against the isolated instrumented linter. Run each independently so existing lint findings cannot skip runtime tests. The [lint guide](../extra-hardened-lint/SKILL.md) explains how to distinguish a nonzero Make status from the linter's own result.

For a new rule, follow its language and profile selection through the frontend and reporter. Check one positive location and one clean case, the rule listing, cache behavior, and the rule reference. ASan covers the linter while it parses those inputs. The target application's tests provide its separate runtime evidence.

## Deliver the result

Lead with the changed behavior or most consequential unresolved finding. Cite affected paths and symbols. Give the effective profile, unit and failure counts, test targets and results, and the documentation checks that ran. Distinguish existing findings, regressions, and unverified paths. Omit unrelated sections and avoid a combined pass score.
