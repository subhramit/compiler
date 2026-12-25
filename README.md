# A toy compiler
Compiler design and implementation project in C for a custom high-level language (with specifications provided), initially scoped as a part of the course "CS F363" (Compiler Construction), Spring '24, BITS Pilani.
## Index
1. [Modules](#modules)
2. [Architecture](#architecture)
3. [Language specifications](#language)
    1. [Keywords](#keywords)
    2. [Identifiers](#identifiers)
    3. [Data Types](#datatypes)
    4. [Functions](#functions)
    5. [Statements](#statements)
    6. [Expressions](#expressions)
4. [File organization](#structure)
5. [Dependencies](#dependencies)
6. [Running the compiler](#running)
7. [Credits](#credits)
8. [License](#license)
<a name="modules"></a>
## 1. Modules 
The compiler comprises a preprocessor, lexical analyzer and predictive parser (syntax checker) with error recovery, plus semantic analysis and an x86-64 assembly backend. <br>

- <ins>**Comment utility**</ins> - Prints source with `%` comments removed. The lexer also handles comments during tokenization. <br>
- <ins>**Lexer**</ins> - Converts the input source code into a stream of valid tokens (lexemes) acceptable as per the language specifications, and identifies lexical errors wherever applicable. Refer to the DFA to see how the tokens are accepted. Also refer to `tokens.txt` inside the `src/lexer/` directory (or the Language specifications document inside the `docs/` directory) to see the list of valid tokens. <br>
- <ins>**Parser**</ins> - Parses the stream of tokens as per the grammar rules of the language using table-driven top-down predictive parsing and generates a parse tree, and identifies syntax errors wherever applicable. Refer to [`src/parser/grammar.txt`](https://github.com/subhramit/compiler/blob/main/src/parser/grammar.txt) (or the Modified LL(1) Grammar document inside the `docs/` directory) to see the grammar rules.
- **Compiler stages** - `src/core/compiler.c` coordinates AST construction in `src/ast/`, validation in `src/semantic/`, and x86-64 emission in `src/codegen/`. `src/core/compiler.h` exposes `emitAssemblyProgram` and `checkProgram`. Semantic validation produces a typed handle consumed by the emitter; diagnostics go to stderr.
- **Runtime** - `src/runtime/runtime.S` is handwritten x86-64 assembly, assembled ahead of time into `build/runtime.o`. Its wrappers use the normal CRT/libc for `printf`, `strtod`, `strtoll`, error reporting and stdio; generated programs link against this object and the CRT/libc.

<a name="architecture"></a>
## 2. Architecture 
This uses a standard [Pipe and Filter](https://www.geeksforgeeks.org/system-design/pipe-and-filter-architecture-system-design/) architecture as usually used for compilers. The input is a stream of data which flows from one component to another directly via a "pipe" (which has a single source of input and output), and is processed at different stages by various "filters" (independent components). Each component performs only one function, which establishes a loosely coupled system.

![Screenshot](docs/architecture.png)

The native compilation path is source → lexer → parse tree → AST → semantic analysis → x86-64 GAS Intel-syntax assembly → assembler + prebuilt runtime object + CRT/libc linker → executable. GCC, Clang or Zig assembles the generated instructions and links the executable.

All directories under `src/` are modules of the compiler. `lexer/` and `parser/` implement lexical and syntax analysis, `ast/` constructs the AST, `semantic/` validates it, and `codegen/` emits assembly. `core/` owns pipeline orchestration, allocation, and diagnostics. Lexer-internal interfaces isolate buffering, keyword lookup, and interning; the small typed parsing stack stays private to `parser.c`.

Each token list owns its interned lexemes. A successful parse transfers that list to the parse tree, and `freeParseTree()` releases both. Grammar tables are owned by each parse operation. AST and semantic data use a per-compilation arena, while the builder, semantic checker, and emitter keep their working state private to their own modules.

Supported native targets are **x86-64 Windows (Win64 ABI, COFF)** and **x86-64 Linux (SysV ABI, ELF)**. This is a native-host backend, not an arbitrary POSIX or cross-compilation backend: macOS/Mach-O and other architectures are unsupported.
<a name="language"></a>
## 3. Language specifications

**Current implementation notes:** [`src/parser/grammar.txt`](src/parser/grammar.txt) is authoritative; the historical language descriptions and examples below are retained for reference. Every function, including `_main`, requires a final `return` statement (`return;` for no values), which some older main examples omit. Type definitions (`endrecord` / `endunion`) and `definetype` declarations have no trailing semicolon. Call arguments and return lists accept variable identifiers only, not constants or expressions (unlike the historical call example below).

The backend implements these rules:

- Integers are signed 64-bit values and reals are IEEE-754 binary64 values (the `int64_t` / `double` representations). Primitive operands must have exactly matching types; there are no implicit primitive casts. Constructed types use nominal identity; `definetype` aliases retain the original type's identity.
- Recursion and forward function calls are rejected. Locals and function outputs must be definitely initialized before use; globals start at zero. Branch/loop initialization analysis is conservative.
- Arithmetic overflow, invalid division, invalid input and invalid union-tag accesses are checked at runtime. Record arithmetic is recursive; scalar operations producing real results for integer record fields truncate toward zero with range checks.
- Each union must be a direct record field with its own primitive sibling named `tagvalue`; multiple union fields cannot share one tag. Nested records are allowed, but standalone unions, unions containing unions (even through records), and variant arithmetic are rejected. Tags are 1-based integral values stored as `int` or `real`; union-field copies check both source and destination tags.
- Record `read` / `write` traverses primitive leaves (one output value per line). Whole-variant I/O processes `tagvalue` first, then remaining fields in declaration order, visiting only the active union member's primitive leaves.
- Semantic/type nesting is limited to 256 and initialization slots to 1,048,576 per type/function; oversized inputs receive diagnostics rather than partial code.

The language supports primitive data types that are used as integers and real numbers. The language also supports record type and union type. The operations on variables of record type are addition and subtraction. These operations can be applied for two operands of record type. The scalar multiplication and division of record variables are also supported. Record type definitions are defined in any function but are available for any other function as well. The language supports modular code in terms of function, which uses call by value mechanism of parameter passing. The function may return many values of different types or may not return any value. The scope ofthe variables is local i.e. the variables are not visible outside the function where they are declared. The variables with prefix 'global' are visible outside the function and can be used within any function. <br> <br>
Sample code:
```kotlin
% Program1.txt
_statistics input parameter list [int c2dbc,int d7,int b2d567] output parameter list [real d2, real c3bcd];
  type real : c3 : global; c3 <--- 3;
  d2 <--- (c2dbc + d7 + b2d567)/c3;
  c3bcd <--- d2*3.23;
  return [d2,c3bcd];
end
```
A semicolon is used as the separator between two statements and a % sign is used to start the comment. The white spaces and comments are non-executable and should be cleaned as a preprocessing step of the lexical analyzer. <br> <br>
The function call is through the statements of following type:
```kotlin
type real : c4;
type real : d3cd6 ;
[c4, d3cd6] <--- call _statistics with parameters [2,3,5];
```
The infix expressions are used in assignment statements. The assignment operator is a bit unusual, a less than symbol followed by three continuous hyphen symbols. <br> <br>
The mathematical operations are many: addition, subtraction, multiplication and division which can be applied to both types of operands integer and real, provided both the operands are of the same type. The operations + and – also add and subtract records, while multiplication and division can be used to perform scalar multiplication and scalar division of record variables. <br> <br>
The program structure is modular such that all function definitions precede the main driver function. Function prototype declarations are not required. Each function definition must have declaration statements first and the return statement only at the end. A return statement is necessary for every function. All other statements such as assignment statements, conditional or iterative statements, input output statements etc. appear before the return statement. A function can have within it a record definition and the same should be available globally. <br>
### **Language Constructs:**
<a name="keywords"></a>
***(i) Keywords*** <br> 
The language supports keywords while, return, main, if, type, read, write, call, input, output, parameter, parameters, list, record, union, definetype, as and so on. A list of all keywords is given in the Language specification document. <br>

<a name="identifiers"></a>
***(ii) Identifiers*** <br>
Identifiers in our language can be categorized into two types: <br>

<ins>**Variable Identifiers**</ins>: The identifiers are the names with the following pattern: <br>
```regex
[b-d][2-7][b-d]*[2-7]*
```
The identifier can be of any length of size varying in the range from 2 to 20. <br> <br>
A sample list of valid identifiers is d2bbbb54, b5cdbcdbcd7654, c6dcdcbcc7722. <br>
The list of invalid identifiers is d2bdcbdcb5c, 2cdc765 and so on. <br>
An identifier cannot be declared multiple times in the same scope and it should be declared before its use. <br>
Also, an identifier declared globally cannot be declared anywhere else in function definitions. <br>

<ins>**Function Identifiers**</ins>: Function identifier names start with an underscore and must have the following pattern:
```regex
[_][a-z|A-Z][a-z|A-Z]*[0-9]*
```
i.e. a function name can have one or more number of English alphabet following the underscore. Also any number of digits can follow towards the trail. A function identifier is of maximum size of 30. <br>

<a name="datatypes"></a>
***(iii) Data Types*** <br> 
The language supports the following types: <br>

<ins>**Integer type**</ins>: The keyword used for representing integer data type is int and will be supported by the underlying architecture. A statically available number of the pattern `[0-9][0-9]*` is of integer type. <br> <br>
<ins>**Real type**</ins>: The keyword used for representing integer data type is real and will be supported by the underlying architecture. A statically available real number has the pattern `[0-9][0-9]*[.][0-9][0-9]` and is of type real. The language also supports exponent and mantissa form of real number representation. The regular expression for the same is `[0-9][0-9]*[.][0-9][0-9][E][+|-|∈][0-9][0-9]` restricting to exactly two digits in the exponent part. <br> <br>
<ins>**Record type**</ins>: This is the constructed data type of the form of the Cartesian product of types of its constituent fields. For example, the following record is defined to be of type 'finance' and its actual type is ***<int, real, int>***, preserving the types and sequence of fields appearing in the record type definition: <br>
```pascal
record #finance
  type int : value;
  type real : rate;
  type int : interest;
endrecord
```
A record type must have at least two fields in it, while there can be any more fields as well. <br>
A variable identifier of type finance is declared as follows:
```pascal
type record #finance : d5bb45;
```
The names of fields start with any alphabet and can have names as words of English alphabet (only small case). The fields are accessed using a dot in an expression as follows:
```kotlin
d5bb45.value <--- 30;
d5bb45.rate <--- 30.5;
```
and so on. The types of these constructed names using variable name and record fields are same as field types defined in the record type definition correspondingly. Nested record definitions are supported in this language. However, the definition of the record type in nested positions cannot be used as standalone definitions. <br> <br>
A test case handling addition operation on two records and use of record variables in parameters list is depicted below. The record type #book declared in _main function is also visible in function _recordDemo1. The language supports name equivalence and not structural equivalence, which means that similar structured record definitions are treated different. For example, #new and #book are the two record types with similar structure (sequence and type of variables) but different names.
```kotlin
_recordDemo1 input parameter list [record #book d5cc34, record #book d2cd]
output parameter list[record #book d3];
  record #new
    type int : value;
    type real : cost;
  endrecord;
  d3 <--- d5cc34 + d2cd;
  return [d3];
end

_main
  record #book
    type int : edition;
    type real : price;
  endrecord;
  type record #book b2;
  type record #book c2;
  type record #book d2;
  type record #new b7bc34;
  b2.edition <--- 3;
  b2.price <--- 24.95;
  c2.edition <--- 2;
  c2.price <--- 98.80;
  % following is a valid statement as the types of d2, b2 and c2 are same
  d2 <--- b2 + c2;
  % Note that d2 <--- b2 + b7bc34; is not type correct as the language follows name equivalence.
  % Note that the types of b2 and b7bc34 are not same.
  [d2] <--- call _recordDemo with parameters [b2,c2];
  write(d2);
end
```
An assignment statement with variables from two different record types is not allowed in the language. Also, once a record type is defined, its re-occurrence anywhere in the program is not allowed and is treated as an error. <br> <br>
A variable of record type can only be multiplied or divided by a scalar (integer or real) i.e. two record type variables cannot be multiplied together nor can be divided by the other. Two operands (variables) of record type can be added, subtracted from one provided the types of the operands match and both the operands are of record type. An addition/subtraction means addition/subtraction of corresponding field values, for example:
```kotlin
type record #finance : d5;
type record #finance : c4;
type record #finance : c3;
c3 <--- c4 + d5;
```
<ins>**Union type**</ins>: A union type is similar to record structure in its lexical formations other than the union keyword used. For example:
```pascal
union #student
  type int : rollno;
  type real : marks;
  type int : age;
endunion
```
As usual, the union data type refers to maximum of all fields memory allocation to the variables. It is understood that the static type checking is not possible for union types and it leads to spurious data access. In order to prevent the users from this situation, "tagged union" is supported in this language where the tag is computed at run time. The tag is part of the variant record following the same syntax as that of the record defining the (a) variant field as the union data type and (b) the fixed field of the tag. The tag can be of any primitive type integer or real.
```pascal
definetype union #student as #newname;
record #taggedunionexample
  type int : tagvalue;
  type newname : field;
endrecord
```
The tagged union variable is defined in the similar way as other variables are. For example:
```pascal
type record #taggedunionexample b7bc34;
```
The variable b7bc34 of type #taggedunionexample which is a variant record has a fixed field tagvalue of integer type and the variant field of union type newname. The tagvalue field is used as:
```pascal
b7bc34.tagvalue = 1;
b7bc34. field.rollno = 23;
write(b7bc34. field.rollno); % No type error
write(b7bc34. field.marks); % Compiler reports the type error – dynamic type checking
b7bc34.tagvalue = 2;
b7bc34. field.marks = 97.5;
b7bc34.tagvalue = 3;
b7bc34. field.age = 21;
```

<ins>**global**</ins>: This defines the scope of the variable as global and the variable specified as global is visible anywhere in the code. The syntax for specifying a variable of any type to be global is as follows:
```pascal
type int : c5d2 : global;
```

<ins>**Type definition (Aliases)**</ins>: The language supports type redefinition using the keyword definetype for record and union data type. For example:
```pascal
definetype union #student as #newname;
definetype record #book as #newbook;
```
Since record and union type definitions are visible anywhere in the program, their type definitions representing equivalent names are also visible anywhere in the program. Hence, the type definition for other records or unions cannot be type defined similar to the ones already defined. <br>

<a name="functions"></a>
***(iv) Functions*** <br> 
There is a main function preceded by the keyword _main. The function definitions precede the function calls. Function names start with an underscore. For example:
```kotlin
_function1
input parameter list [int c2, int d2cd]
output parameter list [int b5d, int d3];
  b5d <--- c2 + 234 - d2cd;
  d3 <--- b5d + 20;
  return [b5d, d3];
end

_main
  type int : b4d333;
  type int : c3ddd34; type int : c2d3; type int : c2d4; read(b4d333); 
  read(c3ddd34);
  [c2d3, c2d4] <--- call _function1 with parameters [b4d333, c3ddd34]; 
  write(c2d3); write(c2d4);
end
```
The language does not support recursive function calls. Also, function overloading is not allowed in the language. Function's actual parameters types should match with those of formal parameters. Even if the type of a single actual parameter in a function call statement does not match with the type of the formal parameter in function definition, it is considered an error.

<a name="statements"></a>
***(v) Statements*** <br> 
The language supports following type of statements: <br>

<ins>**Assignment Statement**</ins>: An expression to the right hand side assigned to an identifier is the form of these statements. For example:
```kotlin
c2ddd2 <--- (4 + 3)*(d3bd - 73);
```
<ins>**Input output statements**</ins>: These are without any format and can take only one variable at a time to read or write. Examples are:
```kotlin
read(b4d333); read(c3ddd34);
[c2d3, c2d4] <--- call _function1 with parameters [b4d333, c3ddd34];
write(c2d3); write(c2d4);
```
If the type of the variable is a record then writing is challenging and writes the values of all fields but if the variable is of variant record type then the write statement only prints the relevant field’s value validated by its tag value at run time.

<ins>**Declaration Statement**</ins>: Declaration statements precede any other statements and cannot be declared in between the function code. A declaration statement for example is:
```pascal
type int : b2cdb234;
```
Each variable is declared in a separate declaration (unlike C where a list of variables of similar type can be declared in one statement e.g. `int a,b,c;`) <br>

<ins>**Return Statement**</ins>: A return statement is the last statement in any function definition. A function not returning any value simply causes the flow of execution control to return to the calling function using the following statement:
```kotlin
return;
```
A function that returns the values; single or multiple, returns a list of in the following format:
```kotlin
return [b5d, d3];
```
<ins>**Iterative Statement**</ins>: There is a single type of iterative statement. A while loop is designed for performing iterations. The example code is:
```pascal
while(c2d3<=d2c3)
  c2d3 = c2d3 + 1;
  write(c2d3);
endwhile
```
<ins>**Conditional Statements**</ins>: Only one type of conditional statement is provided in this language. The 'if' conditional statement is of two forms; 'if-then' and 'if-then-else'. Example code is as follows:
```pascal
if(c7>=d2dc)
then
  write(c7);
else
  write(d2dc);
endif
```
<ins>**Function Call Statement**</ins>: Function Call Statements are used to invoke the function with the given actual input parameters. The returned values are copied in a list of variables as given below:
```kotlin
[c2d3, c2d4] <--- call _function1 with parameters [b4d333, c3ddd34];
```
A function that does not return any value is invoked as below:
```kotlin
call _function1 with parameters [b4d333, c3ddd34];
```
<a name="expressions"></a>
***(vi) Expressions*** <br>
The language supports two kinds of expressions: <br>

<ins>**Arithmetic**</ins>: Supports all expressions in usual infix notation with the precedence of parentheses pair over multiplication and division. While addition and subtraction operators are given less precedence with respect to `*` and `/`. <br>

<ins>**Boolean**</ins>: Conditional expressions control the flow of execution through the while loop. The logical AND and OR operators are `&&&` and `@@@` respectively. An example conditional expression is `(d3<=c5cd) &&& (b4>d2cd234)`. We do not use arithmetic expressions as arguments of boolean expressions, nor do we have record variables used in the boolean expressions.
<a name="structure"></a>
## 4. File organization
Source tree, with generated builds, caches, and legacy executables omitted:

```sh
LC_ALL=C tree -a --dirsfirst --noreport --charset=UTF-8 \
  -I '.git|build|__pycache__|*.pyc|.zig-cache|zig-out|stage1exe|stage1exe.exe'
```

```text
.
├── .github
│   └── workflows
│       └── c-cpp.yml
├── docs
│   ├── DFA.jpg
│   ├── FnF_submission.pdf
│   ├── Language specifications.pdf
│   ├── Modified LL(1) Grammar.pdf
│   ├── architecture.png
│   └── coding_details.pdf
├── scripts
│   ├── format.py
│   └── tidy.py
├── src
│   ├── ast
│   │   ├── ast.h
│   │   ├── ast_builder.c
│   │   └── ast_builder.h
│   ├── codegen
│   │   ├── codegen_x86_64.c
│   │   └── codegen_x86_64.h
│   ├── core
│   │   ├── compilation.c
│   │   ├── compilation.h
│   │   ├── compiler.c
│   │   └── compiler.h
│   ├── lexer
│   │   ├── buffer.c
│   │   ├── buffer.h
│   │   ├── keywords.c
│   │   ├── keywords.h
│   │   ├── lexeme_table.c
│   │   ├── lexeme_table.h
│   │   ├── lexer.c
│   │   ├── lexer.h
│   │   ├── lexer_tools.c
│   │   ├── token.c
│   │   ├── token.h
│   │   ├── token_internal.h
│   │   └── tokens.txt
│   ├── parser
│   │   ├── FIRST.txt
│   │   ├── FOLLOW.txt
│   │   ├── grammar.c
│   │   ├── grammar.h
│   │   ├── grammar.txt
│   │   ├── grammar_symbols.c
│   │   ├── grammar_symbols.h
│   │   ├── parse_tree.c
│   │   ├── parse_tree.h
│   │   ├── parse_tree_internal.h
│   │   ├── parser.c
│   │   ├── parser.h
│   │   └── test_frontend.py
│   ├── platform
│   │   ├── platform.c
│   │   └── platform.h
│   ├── runtime
│   │   └── runtime.S
│   └── semantic
│       ├── semantic.c
│       ├── semantic.h
│       └── validated_program.h
├── tests
│   ├── programs
│   │   └── demo.txt
│   ├── commentremoval_t2.txt
│   ├── lexemesandtokens_t1.txt
│   ├── lexemesandtokens_t2.txt
│   ├── listoferrors_t6.txt
│   ├── output.txt
│   ├── t1.txt
│   ├── t2.txt
│   ├── t3.txt
│   ├── t4.txt
│   ├── t5.txt
│   ├── t6.txt
│   ├── test.txt
│   ├── test_build.py
│   ├── test_compiler.py
│   ├── test_grammar_sets.py
│   └── test_tidy.py
├── .clang-format
├── .clang-tidy
├── .gitignore
├── LICENSE
├── README.md
├── build.cmd
├── build.py
├── driver.c
├── makefile
├── requirements-format.txt
└── requirements-tidy.txt
```

Default build products, including `compiler[.exe]`, `runtime.o`, and the optional `compile_commands.json`, go under `build/`. `make` also creates the legacy `stage1exe` executable. The parser reads `grammar.txt`; `FIRST.txt` and `FOLLOW.txt` are retained as verified reference tables.
## 5. Dependencies <a name="dependencies"></a>
The original frontend was developed using **GCC 11.4.0** on **Ubuntu 22.04.3**. Building the compiler requires a C11 compiler; assembling the handwritten runtime and linking native programs requires an x86-64 GCC/Clang-compatible toolchain, including Zig's `cc` driver, with the normal target CRT/libc. Native output is supported only on x86-64 Windows and Linux, not macOS or arbitrary POSIX systems.

**Python 3** is optional for building (`build.py`) and is required for the test scripts. Windows can use `build.cmd` without Python; **GNU make** is another optional build route.

## 6. To run the compiler <a name="running"></a>

### Build

All build routes compile the compiler's C implementation and assemble `src/runtime/runtime.S` into `build/runtime.o`.

On Windows, build without Python using a local Zig installation or an explicit toolchain executable:

```bat
build.cmd
build.cmd path\to\gcc.exe
```

The first form uses local Zig under `build/toolchain/ziglang/`. A Zig executable can also be supplied explicitly; its `cc` subcommand is inserted automatically. Pass one executable path, not a shell command such as `zig cc`.

Alternatively, use the optional Python helper on Windows or Linux:

```sh
python build.py
python build.py --cc path/to/compiler
```

This produces `build/compiler.exe` on Windows or `build/compiler` on Linux, plus `build/runtime.o`. Tool selection supports an explicit `--cc` executable path, the `CC` environment variable (one executable, not a command with flags), a local Zig installation under `build/toolchain/ziglang/`, and autodetection of `cc`, `gcc`, `clang` or `zig`.

If needed, Python can install an optional project-local Zig toolchain:

```sh
python -m pip install --target build/toolchain ziglang
python build.py --cc build/toolchain/ziglang/zig.exe
```

On Linux, use `build/toolchain/ziglang/zig` instead of `zig.exe`. The pip command downloads Zig into the project without requiring a system-wide installation; this installation method is optional, not a requirement for `build.cmd`.

Alternatively, `make` builds the compiler, `build/runtime.o` and the legacy `stage1exe` (`.exe` on Windows). `make CC='zig cc'` is supported; unlike the CLI's `--cc`, make's `CC` is a build command.

### Native compilation and checks

```sh
build/compiler source.txt -o output [--cc path/to/toolchain] [--runtime path/to/runtime.o]
build/compiler --check source.txt
build/compiler --emit-asm source.txt -o generated.s
build/compiler --help

# Runnable Linux example: supply an integer and a real on standard input
build/compiler tests/programs/demo.txt -o build/demo
./build/demo
```

The bracketed options in the first line are optional. On Windows use `build/compiler.exe`, choose an output such as `build/demo.exe`, and run `build\demo.exe`.

- `--check` validates syntax and semantics only, via `checkProgram`. It generates no code and requires neither a runtime object nor an external toolchain.
- `--emit-asm` writes x86-64 GAS Intel-syntax assembly to a `.s` file for inspection or manual assembly.
- Native compilation emits assembly, then invokes the selected driver to assemble and link it with the prebuilt runtime object and the normal CRT/libc.

Native toolchain selection, in descending precedence, is **`--cc` → `CC` environment variable → build-time default**. Each value is one Zig/GCC/Clang-compatible executable path, not a shell command or flags. Zig's `cc` subcommand is added automatically; no shell is used.

Runtime object selection is **`--runtime` → `RUNTIME` environment variable → build-time absolute `DEFAULT_RUNTIME` path**. The default points to the runtime object built with the compiler. When moving the compiler or using a different runtime location, supply `--runtime` or `RUNTIME`; the object must match the target ABI and object format.

### Tests

With the local Windows Zig toolchain:

```sh
python src/parser/test_frontend.py build/toolchain/ziglang/zig.exe
python tests/test_compiler.py --cc build/toolchain/ziglang/zig.exe
```

On Linux, omit `.exe`; another compatible toolchain executable path may also be supplied. To test an already-built compiler, use:

```sh
python tests/test_compiler.py --compiler build/compiler --cc path/to/toolchain
```

Use `build/compiler.exe` on Windows. The integration suite contains 115 cases; the POSIX-only executable toolchain shim test is skipped on Windows. The frontend suite contains 55 harness runs and compiles each module header on its own, including it twice to check self-contained includes and include guards. The assembly-backend suite has been verified with Zig on Windows and GCC on Linux/WSL; Linux runs also verify that native compilation accepts assembly inputs only.

On Windows, CI uses job-local Zig caches shared by the compiler build, an assembler/linker warm-up step, and the test suite. Tests respect explicitly configured cache directories and otherwise use private per-suite caches; individual compilation deadlines remain 120 seconds.

An optional local check of the grammar reference sets is available with `python -m unittest discover -s tests -p test_grammar_sets.py`. They are properties of `src/parser/grammar.txt`: the parser computes them from the grammar, while `FIRST.txt` and `FOLLOW.txt` are checked reference artifacts.

### C formatting

The C sources and headers follow `.clang-format`. Use the pinned formatter version shared with CI:

```sh
python -m pip install -r requirements-format.txt
python scripts/format.py --check
python scripts/format.py --fix
```

The check reports formatting differences; `--fix` applies them to `driver.c` and C files under `src/`, including newly added modules. CI runs the check as a separate job. The LLVM-based style uses:

- Four-space indentation and continuation indentation, with spaces instead of tabs.
- A space before control-statement parentheses: `if (...)`, `for (...)`, `while (...)`, and `switch (...)`.
- Attached braces and multiline function, conditional, and loop bodies.
- Spaces around binary operators and after commas, with compact parentheses and array subscripts.
- Pointer declarations such as `char *name`, a 100-column line limit, and a final newline.

Formatting preserves include order and existing control-flow structure.

### C static analysis

Clang-tidy **18.1.8**, matching the pinned clang-format release, checks `driver.c`, all C translation units under `src/`, and their project headers. The curated `.clang-tidy` checks cover null and uninitialized accesses, allocation ownership and sizes, C string operations, and suspicious memory expressions. Enabled diagnostics are treated as errors.

On Ubuntu, use Clang 18 to build the compiler and generate its native compilation database, matching the pinned analyzer and its builtin headers:

```sh
sudo apt-get install clang-18
python -m pip install -r requirements-tidy.txt
python build.py --cc clang-18 --compile-commands
python scripts/tidy.py
```

Clang writes a native `-MJ` record for each compiled C source. The build helper validates the complete record set and publishes `build/compile_commands.json` after successful linking. These records supply the real C standard, preprocessor definitions, include paths, and target-platform macros. Regenerate the database after changing the build configuration. `--build-dir` selects another database directory, and `--clang-tidy` selects the analyzer executable; the runner verifies the pinned version and requires database coverage for every project C source, including newly added modules.

CI generates this database and runs static analysis as a separate Linux job. Compiler-native `-MJ` records fit this Clang-only job and preserve the compilation arguments directly. Tooling tests are available through `python -m unittest discover -s tests -p test_build.py` and `python -m unittest discover -s tests -p test_tidy.py`.

### Legacy frontend menu

```sh
build/compiler --legacy input.txt treeoutput.txt
build/compiler input.txt treeoutput.txt
```

The old two-positional-argument invocation is preserved. The original `./stage1exe <Input File> <Output File>` remains available after `make`. Select your required option among the following: <br>
 **0:** To exit <br>
 **1:** To remove comments from the source file and print on the console <br>
 **2:** To perform lexical analysis and print token list on console <br>
 **3:** To perform syntax analysis and print the parse tree into the specified output file <br>
 **4:** To print total CPU time in seconds for lexical and syntax analysis on console

<a name="credits"></a>
## 7. Credits
In alphabetical order,
- [Aditya Thakur](https://github.com/cry0genic)
- [Amal Sayeed](https://github.com/amal-sayeed)
- [Ohiduz Zaman](https://github.com/Ohiduz)
- [Priyansh Patel](https://github.com/PriyanshPatelBits)
- [Rachoita Das](https://github.com/Rachoita-Das)
- [Subhramit Basu](https://github.com/subhramit)
<a name="license"></a>
## 8. License 
This piece of software is licensed under an [MIT License](https://opensource.org/licenses/MIT).  For more details, refer to the [LICENSE](https://github.com/subhramit/compiler/blob/main/LICENSE) file.
