---
name: extra-hardened-docs
description: Write or review Linux-style technical documentation for C and C++ projects. Use for subsystem guides, kernel-doc comments, API contracts, user-visible behavior, and build-checked documentation in reStructuredText or Markdown.
---

# Write Linux-style technical documentation

Identify who must act, what decision they need to make, and which source or test establishes the behavior. Inspect a neighboring page, its index, and the relevant implementation before editing. Follow the target tree's markup and language. In this repository use English Markdown. In a Linux kernel tree follow its reStructuredText and kernel-doc conventions.

## Put the fact where readers will find it

| Reader's question | Primary location | Evidence to inspect |
|---|---|---|
| How do I enable, use, or recover from this behavior? | Administrator guide, CLI help, or user guide | Configuration defaults, command parser, exit paths, logs |
| What can user space rely on across versions? | The existing ABI or userspace API reference | Public header, observable format, compatibility tests |
| How do I call this function safely? | Structured comment at the owning declaration or definition | Callers, lock ordering, lifetime, return paths |
| Why do these modules interact this way? | Subsystem guide linked from its index | Registration, teardown, dependency and failure paths |
| How do maintainers change or test it? | Developer or testing guide | Build targets, fixtures, regression tests |

Give each fact one authoritative home. Link to a contract from the overview. When a page can extract API comments from source, use the extractor. Keep incidental implementation details out of user-visible guarantees.

## Write the contract

- Lead with the behavior and its scope. Name the actor, operation, and object. Put the condition before the action when a wrong choice changes the result.
- Use exact option names, units, defaults, and supported configurations. Distinguish an absent value from zero, an empty result from a failed query, and a default from a guarantee when those cases differ.
- For a procedure, give the starting directory, prerequisites, runnable command, observable success, and the first useful diagnostic on failure. Mark commands that intentionally return a nonzero status.
- For an interface, cover ownership before and after the call, validity of returned data, context and blocking constraints, and recoverable failures. State what remains valid after failure.
- Explain a mechanism when it affects a decision. For example, a cache keyed by the profile can serve a different report filter without rerunning Clang. Changing the profile requires a separate entry.
- Use short declarative paragraphs and specific headings. Use a table for comparable choices and a numbered list only when order matters. Keep the source readable in a terminal. Define specialized terms once. Remove promotional claims and repeated conclusions.

Use the [kernel markup and verification guide](references/kernel-writing.md) for actual kernel files, structured comment syntax, or the mapping to other documentation systems.

## Verify from the reader's starting point

Run applicable examples on the target revision in a disposable output directory. Check observed status, units, filenames, and error text. Avoid executing privileged or externally mutating examples solely to verify prose. Identify those as unexecuted.

Check links from the nearest index, anchors, and generated API entries. Compare warnings with the same build before the edit when the tree has existing warnings. Fix new warnings at their source. In this repository, run `make test` to compare the rule tables with both CLI profiles. Verify changed examples separately.

Deliver the edited pages and a short record of what ran. Flag specific claims that could only be verified by reading the implementation.
