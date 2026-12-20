# Kernel markup and verification

Use the target checkout's [documentation guide](https://github.com/torvalds/linux/tree/master/Documentation/doc-guide) to resolve version differences. The Linux mechanics below apply to kernel trees. The contract and verification practices also transfer to Markdown projects.

## Place and connect the page

Start from the closest existing index under `Documentation/`. Use `admin-guide/` for operation, `userspace-api/` for userspace interfaces, `core-api/` or `driver-api/` for kernel callers, and the subsystem directory for design. Follow the existing `Documentation/ABI/` format when describing a matching ABI entry. Add a new page to the appropriate `toctree`. Check that the document has a path from an index.

Use the [kernel Sphinx conventions](https://docs.kernel.org/doc-guide/sphinx.html). Keep markup sparse. A document title uses matching overline and underline characters. Use `=` for chapter underlines, `-` for sections, and `~` for subsections. Preserve the existing hierarchy when editing a page. Align the adornments with the heading width. Give targets stable, unique labels and preserve inbound links when renaming headings.

Use double backticks for literal identifiers and paths, and indented blocks for commands or output. Omit the shell prompt from commands readers can paste. Use source-relative paths as required by the local directives. Prefer explicit references when a short symbol name could resolve to the wrong object.

## Document a C interface once

Follow the [kernel-doc syntax](https://docs.kernel.org/doc-guide/kernel-doc.html) for exported functions and public types. Put a `/**` block next to the source declaration or definition that the tree extracts. Start with the symbol and a short action. List arguments in declaration order without blank lines between them. Describe meaning, valid ranges, and ownership. A blank comment line separates the parameter list from the longer contract.

This syntax specimen describes a fictional interface. Substitute the actual contract from the implementation.

```c
/**
 * queue_take() - Remove the oldest queued item
 * @queue: Live queue owned by the caller
 * @out: Destination for the item reference
 *
 * Success transfers one reference to the caller. Release the reference
 * with item_put(). On failure, the output pointer is unchanged.
 *
 * Context: Process context. May sleep while acquiring the queue mutex.
 * Return: Zero on success or %-EAGAIN when the queue is empty.
 */
int queue_take(struct item_queue *queue, struct item **out);
```

Describe required locks, locks taken internally, and whether sleeping is allowed in `Context:`. Place `Return:` last for values and error semantics. For a void operation, explain side effects in the body. For a struct, union, or enum, identify each public member with its actual name. Use `@argument` for a parameter, `%CONSTANT` for a constant, `function()` for a function, and `&struct type` for a structure reference.

A guide can include a selected API with a directive like the following. The source path is relative to the kernel root. Check which identifiers the local parser supports.

```rst
.. kernel-doc:: lib/bitmap.c
   :identifiers: bitmap_parselist
```

## Check the output

From the kernel root, find the parser in the current tree. Replace the source file and documentation subtree with the ones you changed.

```sh
if test -x tools/docs/kernel-doc; then
    tools/docs/kernel-doc -v -none lib/bitmap.c
elif test -x scripts/kernel-doc; then
    scripts/kernel-doc -v -none lib/bitmap.c
else
    printf '%s\n' 'Locate the kernel-doc parser in this checkout.' >&2
    exit 1
fi
make SPHINXDIRS=core-api htmldocs
```

Inspect parser warnings even after a successful command. Check that the rendered page includes the intended signature, reference targets, and navigation. A subtree build can omit external targets. Use `make htmldocs` for cross-tree changes when dependencies are available. See [the kernel documentation contribution guide](https://github.com/torvalds/linux/blob/master/Documentation/doc-guide/contributing.rst) for warning triage and reference checks.

For a Markdown project, preserve the local heading syntax, use relative links, and name the existing test or build command that validates the page. For a C++ library that already uses Doxygen, carry over the parameter, lifetime, concurrency, and result information using its current tags.
