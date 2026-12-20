# Rule reference

Use the ID in a diagnostic to find the condition that triggered it. Pass the same ID to `--rules` to report only that check. The tables describe what `extra-harden-lint` detects. MISRA IDs refer to the corresponding guidelines. The `linux-` and `mysql-` IDs are specific to this tool.

| Language | MISRA checks in both profiles | Additional checks enabled by default |
|---|---|---|
| C | [55 MISRA C checks](#misra-checks) | [11 layout checks](#layout-checks) and [14 Linux kernel checks](#linux-kernel-checks) |
| C++ | [50 MISRA C++ checks](#misra-checks) | [11 layout checks](#layout-checks) and [14 MySQL checks](#mysql-checks) |

`--no-extended` disables both the layout checks and the language-specific additions. It leaves all MISRA checks available. A supplementary convention never relaxes a MISRA check. For example, the C checker still requires braces around a single-statement branch, even where the kernel style guide permits omitting them.

## Scope and sources

| Rule family | Reference material |
|---|---|
| MISRA C | [MISRA C:2025](https://misra.org.uk/product/misra-c2025/), [language scope](https://misra.org.uk/misra-c/), [errata](https://misra.org.uk/misra-c-errata/), [MathWorks rule index](https://www.mathworks.com/help/bugfinder/misra-c-2025-reference.html) |
| MISRA C++ | [MISRA C++:2023](https://misra.org.uk/product/misra-cpp2023/), [TC1:2026](https://misra.org.uk/misra-c2023-tc-update/), [MathWorks rule index](https://www.mathworks.com/help/bugfinder/misra-cpp-2023-rules-and-directives.html), [Perforce QAC index](https://help.perforce.com/qac/enforcement/doc/MISRA_M2CPP.html) |
| Linux kernel | [Kernel coding style](https://docs.kernel.org/process/coding-style.html) and [deprecated interfaces and language features](https://docs.kernel.org/process/deprecated.html) |
| MySQL | [New code guidelines](https://dev.mysql.com/doc/dev/mysql-server/26.10.0/PAGE_CODING_GUIDELINES.html), [MySQL formatting configuration](https://github.com/mysql/mysql-server/blob/trunk/.clang-format), and the [Google C++ style guide](https://google.github.io/styleguide/cppguide.html) |

The MISRA mappings use public references and project tests. The project does not distribute the licensed texts or verify every exception and corrigendum against them. Coverage excludes process directives, deviation approvals, the complete MISRA essential type model, and whole-program data flow.

Clang analyzes the active preprocessor branches in each translation unit. The linter skips system header bodies and most system macro expansions. Compiler versions and diagnostic pragmas can affect checks derived from Clang warnings. An error during parsing can prevent syntax tree checks for the affected unit. See the [exit status table](README.md#interpret-results).

## MISRA checks

Each row describes a condition that produces a finding. A dash means the tool has no corresponding check in that language. The [C fixtures](tests/fixtures/violations.c) and [C++ fixtures](tests/fixtures/violations.cpp) identify the expected findings by source line.

### Declarations and object lifetime

| C ID | C++ ID | Reported condition |
|---|---|---|
| `c-6.2` | `cpp-12.2.3` | A named signed bit-field has a constant width of one bit. |
| `c-6.3` | — | A union contains a bit-field. |
| — | `cpp-12.2.1` | A field is a bit-field. |
| `c-8.2` | — | A function lacks a written prototype or has an unnamed parameter. |
| `c-8.10` | — | A function declared `inline` lacks `static`. |
| `c-8.11` | `cpp-6.0.2` | An externally visible array has an incomplete array type. |
| `c-8.14` | — | A variable, parameter, or field has a top-level `restrict` qualifier. |
| — | `cpp-0.2.2` | A function definition has an unreferenced named parameter without an unused attribute. Implicit and defaulted functions are excluded. |
| — | `cpp-6.7.1` | A local static variable is mutable. The check excludes thread-local and `constexpr` variables. |
| `c-9.1` | `cpp-11.6.2` | Clang reports a possible read of an uninitialized variable. |
| `c-18.5` | `cpp-11.3.2` | A variable, parameter, or field has more than two consecutive outer pointer levels. |
| `c-18.6` | `cpp-6.8.2` | Clang reports a returned address or reference to stack storage. The check does not track other escape paths. |
| `c-18.7` | — | A field has an incomplete array type, as in a flexible array member. |
| `c-18.8` | — | A declaration has a variable-length array type. |
| `c-19.2` | `cpp-12.3.1` | The source explicitly declares a union. |
| — | `cpp-10.2.2` | An enumeration definition is unscoped. |
| — | `cpp-10.4.1` | A statement contains inline assembly. |

### Literals, pointers, and conversions

| C ID | C++ ID | Reported condition |
|---|---|---|
| `c-7.1` | `cpp-5.13.3` | An integer literal uses octal notation. |
| `c-7.2` | `cpp-5.13.4` | Clang assigns an unsigned type to an integer literal that lacks a `u` or `U` suffix. |
| `c-7.3` | `cpp-5.13.5` | A numeric literal uses lowercase `l`. The C++ check examines the first suffix character. |
| `c-11.5` | — | An expression converts a `void` pointer to an object pointer. Clang null pointer conversions are excluded. |
| `c-11.8` | `cpp-8.2.3` | A pointer conversion removes `const` or `volatile` at a pointee level. C++ checks explicit casts, including reference casts. The C check does not track atomic qualification. |
| `c-11.9` | — | An integer null pointer constant converts to a pointer outside a macro or a direct initializer list. |
| `c-11.11` | — | A pointer acts as a Boolean in a control condition, conditional operator, or logical expression. |
| — | `cpp-7.11.1` | A null pointer or null member pointer conversion uses a source other than `nullptr` or another expression of its type. |
| — | `cpp-8.2.2` | The source uses a C-style cast or a scalar functional cast. Casts to `void`, list initialization, and constructor calls are excluded. |
| — | `cpp-8.2.5` | The source uses `reinterpret_cast`. |
| — | `cpp-8.2.6` | An explicit cast converts a `void` pointer or a non-null integer or enum value to an object pointer. |
| — | `cpp-8.2.7` | An explicit cast converts a pointer to an integer. |

### Expressions and function calls

| C ID | C++ ID | Reported condition |
|---|---|---|
| `c-12.3` | `cpp-8.19.1` | An expression uses the built-in comma operator. |
| `c-12.5` | — | `sizeof` takes a parameter originally declared as an array. |
| `c-13.4` | `cpp-8.18.2` | An expression uses the result of a built-in assignment. |
| `c-13.6` | — | Clang finds a possible side effect in the expression operand of `sizeof`. |
| `c-17.2` | `cpp-8.2.10` | A direct call forms part of a recursion cycle within the translation unit. |
| `c-17.4` | `cpp-9.6.5` | Clang reports that control can leave a non-void function without a result. |
| `c-17.7` | `cpp-0.1.2` | A statement directly discards a non-void call result. The check skips explicit casts to `void`, type-dependent calls, and C++ operator calls. |
| `c-17.8` | — | An assignment, increment, or decrement directly modifies a parameter. |
| `c-18.4` | — | A built-in addition, subtraction, `+=`, or `-=` has a pointer operand. |
| — | `cpp-8.3.1` | Unary minus has an unsigned integer operand after promotion. |
| — | `cpp-8.3.2` | An expression uses built-in unary plus. |

The [call graph](src/calls.cpp) uses direct callees resolved by Clang. It reports each call site in a cycle, including self-recursion. It cannot resolve cycles across translation units, arbitrary function pointer targets, or every virtual dispatch.

### Control flow and exceptions

| C ID | C++ ID | Reported condition |
|---|---|---|
| `c-14.4` | — | A branch or loop condition fails the Boolean expression check. It recognizes Boolean types, comparisons, logical operations, and conditional expressions with two Boolean results. Pointer tests have a separate ID. |
| `c-15.1` | `cpp-9.6.1` | A statement uses `goto`. |
| `c-15.2` | `cpp-9.6.3` | A `goto` targets an earlier label. |
| `c-15.5` | — | A `return` is not the final direct statement of the function body. This includes returns inside nested blocks. |
| `c-15.6` | `cpp-9.3.1` | A branch, loop, or switch body lacks braces. An `else if` chain may use an unbraced `if` after `else`. |
| `c-15.7` | `cpp-9.4.1` | An `else if` chain lacks a final `else`. |
| `c-16.3` | — | Clang reports implicit fallthrough to another switch label. |
| `c-16.4` | — | A switch lacks a `default` label. |
| `c-16.5` | — | The `default` label is neither first nor last. |
| `c-16.6` | — | A switch has fewer than two distinct groups of labels. |
| `c-16.7` | — | A switch uses a Boolean controlling expression. |
| — | `cpp-9.4.2` | A switch has an implicit fallthrough, fewer than two groups, or no `default`. The last condition excludes exhaustive switches over enums without a fixed underlying type. |
| — | `cpp-18.1.1` | A `throw` expression throws a pointer. |
| — | `cpp-18.3.2` | A handler catches a class object by value. |

Adjacent labels that share a statement count as one group. The switch checks do not prove that every path terminates the group.

### Preprocessing and headers

| C ID | C++ ID | Reported condition |
|---|---|---|
| `c-17.1` | — | Code includes `stdarg.h`. |
| `c-20.5` | `cpp-19.0.4` | C reports any `#undef`. C++ reports it when the macro has no active definition in the same file. |
| `c-20.9` | `cpp-19.1.3` | Clang reports an undefined identifier in a preprocessor condition. |
| `c-20.10` | `cpp-19.3.1` | A macro replacement list uses `#` or `##`. The check reports the first such token. |
| `c-21.4` | `cpp-21.10.2` | Code includes `setjmp.h`. C++ also checks `csetjmp`. |
| `c-21.5` | — | Code includes `signal.h`. |
| `c-21.11` | — | Code includes `tgmath.h`. |
| `c-21.12` | — | Code includes `fenv.h`. |
| — | `cpp-19.0.2` | Code defines a function-like macro. |
| — | `cpp-19.6.1` | The preprocessor encounters a pragma directive. |
| — | `cpp-21.2.4` | Code expands the `offsetof` macro. |

### Memory and library calls

The [library checker](src/calls.cpp) matches direct calls to recognized built-ins and system declarations. The linked source lists the exact function names. The checker does not infer allocations inside containers or custom allocators.

| C ID | C++ ID | Reported condition |
|---|---|---|
| `c-21.3` | `cpp-21.6.1` | Code calls `malloc`, `calloc`, `realloc`, `aligned_alloc`, or `free`. C++ also checks `new` without placement arguments, `delete`, `std::make_unique`, `std::make_shared`, and `std::allocate_shared`. |
| — | `cpp-21.6.2` | Code uses one of the C allocation functions above, `new` without placement arguments, `delete`, or `std::unique_ptr::release`. One operation can trigger both C++ memory checks. |
| `c-21.6` | `cpp-30.0.1` | Code calls a supported C I/O function, including formatted, stream, file, and wide-character I/O. |
| `c-21.7` | `cpp-21.2.1` | Code calls `atof`, `atoi`, `atol`, or `atoll`. |
| `c-21.8` | `cpp-18.5.2` | Code calls `exit`, `_Exit`, `abort`, or `quick_exit`. C++ also checks `std::terminate`. |
| `c-21.9` | — | Code calls `qsort` or `bsearch`. |
| `c-21.10` | — | Code calls a supported time, date, or time-formatting function. |
| `c-21.21` | `cpp-21.2.3` | Code calls `system`. |
| `c-21.24` | — | Code calls `rand` or `srand`. |
| — | `cpp-24.5.1` | Code calls a supported narrow or wide C character classification or case-conversion function. |
| — | `cpp-24.5.2` | Code calls `memcpy`, `memmove`, or `memcmp`. |
| — | `cpp-25.5.1` | Code calls `setlocale`. |

## Layout checks

These checks use [source tokens](src/layout.cpp) and [syntax tree locations](src/extra.cpp). They examine active user code and preserve the distinction between code, comments, and literal contents. Macro-generated declarations, continuation lines, and complex declarators can limit accuracy. The [supplementary tests](tests/test_extended.py) include an example for each ID.

| C ID | C++ ID | Reported condition |
|---|---|---|
| `linux-indent` | `mysql-indent` | A direct statement starts at the wrong depth relative to its block. C expects one tab per level and checks for leading spaces at common block boundaries. C++ expects two spaces per level, with extra indentation inside switch cases. |
| `linux-trailing-space` | `mysql-trailing-space` | A gap between tokens contains spaces or tabs at the end of a line or file. |
| `linux-line-length` | `mysql-line-length` | A code token extends beyond column 80. Tabs advance to the next eight-column stop. Each UTF-8 code point counts as one column. The check skips directives, comment tokens, and the rest of a line once it reaches a string literal. |
| `linux-function-brace` | `mysql-function-brace` | A C function's opening brace shares a line with the signature, or a C++ function's brace does not follow a space on the same line. |
| `linux-control-brace` | `mysql-control-brace` | A control block's opening brace starts a new line or lacks a preceding space. |
| `linux-else-placement` | `mysql-else-placement` | An `else` starts on a different line from the previous block's closing brace. |
| `linux-control-space` | `mysql-control-space` | An opening parenthesis immediately follows `if`, `for`, `while`, or `switch`. C++ also checks `catch`. |
| `linux-paren-space` | `mysql-paren-space` | A same-line gap separates a parenthesis from the expression inside it. |
| `linux-sizeof-space` | `mysql-sizeof-space` | Whitespace separates `sizeof` from its opening parenthesis on the same line. |
| `linux-pointer` | `mysql-pointer` | A pointer marker is separated from the variable, parameter, or field name, or attached to the type. C++ also checks reference markers. |
| `linux-operator-space` | `mysql-operator-space` | A built-in binary operator or initializer `=` lacks surrounding whitespace. The check skips comma and pointer-to-member operators. |

## Linux kernel checks

These additional C checks apply to all C translation units, including userspace code. The kernel API checks match names, so project functions with the same names can trigger findings.

| ID | Reported condition |
|---|---|
| `linux-multiple-statements` | Two adjacent statements in the same block share a line. |
| `linux-multiple-declarations` | One declaration introduces multiple variables or fields. |
| `linux-extern-function` | A function prototype explicitly uses `extern`. |
| `linux-enum-name` | An enumeration constant contains a lowercase ASCII letter. |
| `linux-macro-name` | An object-like macro with a numeric, character, or string literal has a lowercase letter in its name. |
| `linux-macro-control` | A replacement list contains `return` or `goto`. |
| `linux-macro-statements` | A replacement list contains a nonfinal semicolon outside parentheses and lacks a `do { … } while (0)` wrapper. |
| `linux-macro-expression` | An object-like macro containing a literal has an unparenthesized arithmetic, shift, or bitwise operator after its first token. |
| `linux-bool-literal` | An integer literal `0` or `1` outside a macro implicitly converts to a Boolean. |
| `linux-string-copy` | Code calls or expands a macro named `strcpy`, `strncpy`, or `strlcpy`. |
| `linux-simple-strto` | Code calls `simple_strtol`, `simple_strtoll`, `simple_strtoul`, or `simple_strtoull`. |
| `linux-bug` | Code expands `BUG` or `BUG_ON`. |
| `linux-alloc-arithmetic` | The first argument of `kmalloc`, `kzalloc`, `vmalloc`, `vzalloc`, `kvmalloc`, or `kvzalloc` has addition, multiplication, or a left shift as its outermost operation. |
| `linux-zero-tail` | The last field of a record is a zero-length array. The MISRA C flexible array check remains active. |

## MySQL checks

These additional C++ checks follow the MySQL conventions for new code. The naming checks use the project's `m_` and `s_` prefixes. Legacy MySQL naming conventions are outside this profile.

| ID | Reported condition |
|---|---|
| `mysql-tabs` | A gap between tokens contains a tab. |
| `mysql-multi-pointer` | A declaration introduces multiple variables or fields and includes a pointer or reference. |
| `mysql-member-name` | An instance field lacks `m_` or a valid lowercase suffix. |
| `mysql-static-member-name` | A static data member lacks `s_` or a valid lowercase suffix. The check skips out-of-class definitions. |
| `mysql-type-name` | A class, struct, union, enum, or type alias has a name that contains an underscore or begins with a character other than an uppercase ASCII letter. |
| `mysql-variable-name` | A variable or parameter starts with an underscore or contains an uppercase ASCII letter. The check allows `const` names that start with `k` followed by an uppercase letter. |
| `mysql-using-namespace` | Code imports an entire namespace with a using-directive. |
| `mysql-inline-namespace` | A namespace is inline. |
| `mysql-inheritance` | A base class has nonpublic access, including the default private inheritance of a `class`. |
| `mysql-override` | An overriding method repeats `virtual`, specifies both `override` and `final`, or omits both specifiers. |
| `mysql-explicit-ctor` | A constructor callable with one argument lacks `explicit`. The check skips deleted, copy, move, and `std::initializer_list` constructors. |
| `mysql-explicit-conversion` | A conversion operator lacks `explicit`. |
| `mysql-exceptions` | The source contains a `throw` expression or a `try` block. |
| `mysql-include-path` | An include path contains a standalone `.` or `..` component separated by forward slashes. |

A valid member suffix is nonempty, starts with a character other than an underscore, and contains no uppercase ASCII letters. Template-dependent names and overloads can remain unresolved until instantiation.
