# VB6 Advanced Features Implementation Summary


## Table of Contents

- [Implementation Date: January 24, 2026](#implementation-date-january-24-2026)
- [1. CLASS MODULES](#1-class-modules)
  - [Infrastructure](#infrastructure)
  - [Parsing](#parsing)
  - [Runtime](#runtime)
  - [Example](#example)
- [2. PROPERTY PROCEDURES](#2-property-procedures)
  - [AST Enhancements](#ast-enhancements)
  - [Parsing](#parsing)
  - [Runtime Framework](#runtime-framework)
  - [Example](#example)
- [3. OOP KEYWORDS](#3-oop-keywords)
  - [Friend Visibility](#friend-visibility)
  - [Implements Interface](#implements-interface)
  - [WithEvents](#withevents)
  - [Example](#example)
- [4. FILE MODE KEYWORDS](#4-file-mode-keywords)
  - [Enhanced Open Statement](#enhanced-open-statement)
  - [Implementation Details](#implementation-details)
  - [Example](#example)
- [5. DECLARE/FFI INFRASTRUCTURE](#5-declareffi-infrastructure)
  - [DeclareStatement Enhancements](#declarestatement-enhancements)
  - [Runtime FFI Support](#runtime-ffi-support)
  - [Parsing](#parsing)
  - [Example](#example)
- [6. ADDITIONAL ENHANCEMENTS](#6-additional-enhancements)
  - [Visibility Enum](#visibility-enum)
  - [SubDefinition Enhancements](#subdefinition-enhancements)
  - [VariableDefinition Enhancements](#variabledefinition-enhancements)
- [FILES MODIFIED](#files-modified)
  - [Core Infrastructure](#core-infrastructure)
  - [New Implementation Files](#new-implementation-files)
  - [Parsing](#parsing)
  - [Expression Evaluation](#expression-evaluation)
- [TEST FILES CREATED](#test-files-created)
- [COMPILATION STATUS](#compilation-status)
- [FEATURE COMPLETENESS](#feature-completeness)
  - [✅ Fully Operational](#fully-operational)
  - [⚙️ Runtime Framework in Place](#runtime-framework-in-place)
  - [📋 Ready for Enhancement](#ready-for-enhancement)
- [NEXT STEPS (Optional Enhancements)](#next-steps-optional-enhancements)
- [SUMMARY](#summary)
- [7. COM-STYLE OBJECT CLASSES](#7-com-style-object-classes)
  - [VGCollection](#vgcollection)
  - [VGRegEx + VGRegExMatch](#vgregex-vgregexmatch)
  - [VGHttpRequest](#vghttprequest)
  - [VGTimer](#vgtimer)
  - [Files Added](#files-added)
- [8. VB6 GLOBAL OBJECTS](#8-vb6-global-objects)
- [9. GoSub/Return](#9-gosubreturn)
- [10. FILE I/O BYTECODE OPCODES](#10-file-io-bytecode-opcodes)
- [11. USER-DEFINED TYPES — Enhanced](#11-user-defined-types--enhanced)
  - [Overview](#overview)
  - [Fixed-Length Strings](#fixed-length-strings)
  - [Strict Member Type Checking](#strict-member-type-checking)
  - [IntelliSense for Struct Members](#intellisense-for-struct-members)
  - [Infrastructure](#infrastructure)
- [12. FINANCIAL FUNCTIONS](#12-financial-functions)
  - [Loan/Annuity Functions](#loanannuity-functions)
  - [Investment Analysis Functions](#investment-analysis-functions)
  - [Depreciation Functions](#depreciation-functions)
  - [Example: Mortgage Calculator](#example-mortgage-calculator)
  - [Example: Investment Analysis](#example-investment-analysis)


## Table of Contents

- [Implementation Date: January 24, 2026](#implementation-date-january-24-2026)
- [1. CLASS MODULES](#1-class-modules)
  - [Infrastructure](#infrastructure)
  - [Parsing](#parsing)
  - [Runtime](#runtime)
  - [Example](#example)
- [2. PROPERTY PROCEDURES](#2-property-procedures)
  - [AST Enhancements](#ast-enhancements)
  - [Parsing](#parsing)
  - [Runtime Framework](#runtime-framework)
  - [Example](#example)
- [3. OOP KEYWORDS](#3-oop-keywords)
  - [Friend Visibility](#friend-visibility)
  - [Implements Interface](#implements-interface)
  - [WithEvents](#withevents)
  - [Example](#example)
- [4. FILE MODE KEYWORDS](#4-file-mode-keywords)
  - [Enhanced Open Statement](#enhanced-open-statement)
  - [Implementation Details](#implementation-details)
  - [Example](#example)
- [5. DECLARE/FFI INFRASTRUCTURE](#5-declareffi-infrastructure)
  - [DeclareStatement Enhancements](#declarestatement-enhancements)
  - [Runtime FFI Support](#runtime-ffi-support)
  - [Parsing](#parsing)
  - [Example](#example)
- [6. ADDITIONAL ENHANCEMENTS](#6-additional-enhancements)
  - [Visibility Enum](#visibility-enum)
  - [SubDefinition Enhancements](#subdefinition-enhancements)
  - [VariableDefinition Enhancements](#variabledefinition-enhancements)
- [FILES MODIFIED](#files-modified)
  - [Core Infrastructure](#core-infrastructure)
  - [New Implementation Files](#new-implementation-files)
  - [Parsing](#parsing)
  - [Expression Evaluation](#expression-evaluation)
- [TEST FILES CREATED](#test-files-created)
- [COMPILATION STATUS](#compilation-status)
- [FEATURE COMPLETENESS](#feature-completeness)
  - [✅ Fully Operational](#fully-operational)
  - [⚙️ Runtime Framework in Place](#runtime-framework-in-place)
  - [📋 Ready for Enhancement](#ready-for-enhancement)
- [NEXT STEPS (Optional Enhancements)](#next-steps-optional-enhancements)
- [SUMMARY](#summary)
- [7. COM-STYLE OBJECT CLASSES](#7-com-style-object-classes)
  - [VGCollection](#vgcollection)
  - [VGRegEx + VGRegExMatch](#vgregex-vgregexmatch)
  - [VGHttpRequest](#vghttprequest)
  - [VGTimer](#vgtimer)
  - [Files Added](#files-added)
- [8. VB6 GLOBAL OBJECTS](#8-vb6-global-objects)
- [9. GoSub/Return](#9-gosubreturn)
- [10. FILE I/O BYTECODE OPCODES](#10-file-io-bytecode-opcodes)
- [11. USER-DEFINED TYPES — Enhanced](#11-user-defined-types--enhanced)
  - [Overview](#overview)
  - [Fixed-Length Strings](#fixed-length-strings)
  - [Strict Member Type Checking](#strict-member-type-checking)
  - [IntelliSense for Struct Members](#intellisense-for-struct-members)
  - [Infrastructure](#infrastructure)
- [12. FINANCIAL FUNCTIONS](#12-financial-functions)
  - [Loan/Annuity Functions](#loanannuity-functions)
  - [Investment Analysis Functions](#investment-analysis-functions)
  - [Depreciation Functions](#depreciation-functions)
  - [Example: Mortgage Calculator](#example-mortgage-calculator)
  - [Example: Investment Analysis](#example-investment-analysis)


## Table of Contents

- [Implementation Date: January 24, 2026](#implementation-date-january-24-2026)
- [1. CLASS MODULES](#1-class-modules)
  - [Infrastructure](#infrastructure)
  - [Parsing](#parsing)
  - [Runtime](#runtime)
  - [Example](#example)
- [2. PROPERTY PROCEDURES](#2-property-procedures)
  - [AST Enhancements](#ast-enhancements)
  - [Parsing](#parsing)
  - [Runtime Framework](#runtime-framework)
  - [Example](#example)
- [3. OOP KEYWORDS](#3-oop-keywords)
  - [Friend Visibility](#friend-visibility)
  - [Implements Interface](#implements-interface)
  - [WithEvents](#withevents)
  - [Example](#example)
- [4. FILE MODE KEYWORDS](#4-file-mode-keywords)
  - [Enhanced Open Statement](#enhanced-open-statement)
  - [Implementation Details](#implementation-details)
  - [Example](#example)
- [5. DECLARE/FFI INFRASTRUCTURE](#5-declareffi-infrastructure)
  - [DeclareStatement Enhancements](#declarestatement-enhancements)
  - [Runtime FFI Support](#runtime-ffi-support)
  - [Parsing](#parsing)
  - [Example](#example)
- [6. ADDITIONAL ENHANCEMENTS](#6-additional-enhancements)
  - [Visibility Enum](#visibility-enum)
  - [SubDefinition Enhancements](#subdefinition-enhancements)
  - [VariableDefinition Enhancements](#variabledefinition-enhancements)
- [FILES MODIFIED](#files-modified)
  - [Core Infrastructure](#core-infrastructure)
  - [New Implementation Files](#new-implementation-files)
  - [Parsing](#parsing)
  - [Expression Evaluation](#expression-evaluation)
- [TEST FILES CREATED](#test-files-created)
- [COMPILATION STATUS](#compilation-status)
- [FEATURE COMPLETENESS](#feature-completeness)
  - [✅ Fully Operational](#fully-operational)
  - [⚙️ Runtime Framework in Place](#runtime-framework-in-place)
  - [📋 Ready for Enhancement](#ready-for-enhancement)
- [NEXT STEPS (Optional Enhancements)](#next-steps-optional-enhancements)
- [SUMMARY](#summary)
- [7. COM-STYLE OBJECT CLASSES](#7-com-style-object-classes)
  - [VGCollection](#vgcollection)
  - [VGRegEx + VGRegExMatch](#vgregex-vgregexmatch)
  - [VGHttpRequest](#vghttprequest)
  - [VGTimer](#vgtimer)
  - [Files Added](#files-added)
- [8. VB6 GLOBAL OBJECTS](#8-vb6-global-objects)
- [9. GoSub/Return](#9-gosubreturn)
- [10. FILE I/O BYTECODE OPCODES](#10-file-io-bytecode-opcodes)
- [11. USER-DEFINED TYPES — Enhanced](#11-user-defined-types--enhanced)
  - [Overview](#overview)
  - [Fixed-Length Strings](#fixed-length-strings)
  - [Strict Member Type Checking](#strict-member-type-checking)
  - [IntelliSense for Struct Members](#intellisense-for-struct-members)
  - [Infrastructure](#infrastructure)
- [12. FINANCIAL FUNCTIONS](#12-financial-functions)
  - [Loan/Annuity Functions](#loanannuity-functions)
  - [Investment Analysis Functions](#investment-analysis-functions)
  - [Depreciation Functions](#depreciation-functions)
  - [Example: Mortgage Calculator](#example-mortgage-calculator)
  - [Example: Investment Analysis](#example-investment-analysis)


## Table of Contents

- [Implementation Date: January 24, 2026](#implementation-date-january-24-2026)
- [1. CLASS MODULES](#1-class-modules)
  - [Infrastructure](#infrastructure)
  - [Parsing](#parsing)
  - [Runtime](#runtime)
  - [Example](#example)
- [2. PROPERTY PROCEDURES](#2-property-procedures)
  - [AST Enhancements](#ast-enhancements)
  - [Parsing](#parsing)
  - [Runtime Framework](#runtime-framework)
  - [Example](#example)
- [3. OOP KEYWORDS](#3-oop-keywords)
  - [Friend Visibility](#friend-visibility)
  - [Implements Interface](#implements-interface)
  - [WithEvents](#withevents)
  - [Example](#example)
- [4. FILE MODE KEYWORDS](#4-file-mode-keywords)
  - [Enhanced Open Statement](#enhanced-open-statement)
  - [Implementation Details](#implementation-details)
  - [Example](#example)
- [5. DECLARE/FFI INFRASTRUCTURE](#5-declareffi-infrastructure)
  - [DeclareStatement Enhancements](#declarestatement-enhancements)
  - [Runtime FFI Support](#runtime-ffi-support)
  - [Parsing](#parsing)
  - [Example](#example)
- [6. ADDITIONAL ENHANCEMENTS](#6-additional-enhancements)
  - [Visibility Enum](#visibility-enum)
  - [SubDefinition Enhancements](#subdefinition-enhancements)
  - [VariableDefinition Enhancements](#variabledefinition-enhancements)
- [FILES MODIFIED](#files-modified)
  - [Core Infrastructure](#core-infrastructure)
  - [New Implementation Files](#new-implementation-files)
  - [Parsing](#parsing)
  - [Expression Evaluation](#expression-evaluation)
- [TEST FILES CREATED](#test-files-created)
- [COMPILATION STATUS](#compilation-status)
- [FEATURE COMPLETENESS](#feature-completeness)
  - [✅ Fully Operational](#fully-operational)
  - [⚙️ Runtime Framework in Place](#runtime-framework-in-place)
  - [📋 Ready for Enhancement](#ready-for-enhancement)
- [NEXT STEPS (Optional Enhancements)](#next-steps-optional-enhancements)
- [SUMMARY](#summary)
- [7. COM-STYLE OBJECT CLASSES](#7-com-style-object-classes)
  - [VGCollection](#vgcollection)
  - [VGRegEx + VGRegExMatch](#vgregex-vgregexmatch)
  - [VGHttpRequest](#vghttprequest)
  - [VGTimer](#vgtimer)
  - [Files Added](#files-added)
- [8. VB6 GLOBAL OBJECTS](#8-vb6-global-objects)
- [9. GoSub/Return](#9-gosubreturn)
- [10. FILE I/O BYTECODE OPCODES](#10-file-io-bytecode-opcodes)
- [11. USER-DEFINED TYPES — Enhanced](#11-user-defined-types--enhanced)
  - [Overview](#overview)
  - [Fixed-Length Strings](#fixed-length-strings)
  - [Strict Member Type Checking](#strict-member-type-checking)
  - [IntelliSense for Struct Members](#intellisense-for-struct-members)
  - [Infrastructure](#infrastructure)
- [12. FINANCIAL FUNCTIONS](#12-financial-functions)
  - [Loan/Annuity Functions](#loanannuity-functions)
  - [Investment Analysis Functions](#investment-analysis-functions)
  - [Depreciation Functions](#depreciation-functions)
  - [Example: Mortgage Calculator](#example-mortgage-calculator)
  - [Example: Investment Analysis](#example-investment-analysis)


## Implementation Date: January 24, 2026

This is a historical implementation summary, not a claim of full VB6 parity. Current behavior and limitations are summarized under Feature Completeness and in [Known Issues](../KNOWN_ISSUES.md).

---

## 1. CLASS MODULES

### Infrastructure
- **ClassDefinition** AST node with class metadata
- Class registry in VisualGasicInstance for runtime tracking
- Object instance storage with unique IDs
- Member variable initialization with defaults

### Parsing
- Full class body parsing with visibility modifiers
- Member variable declarations (Public/Private/Friend)
- Method and function definitions within classes
- Constructor and destructor recognition
- Implements statement parsing

### Runtime
- `instantiate_class()` - Creates new class instances
- `execute_class_method()` - Executes methods in object context
- `get_object_member()` / `set_object_member()` - Property access
- `call_object_method()` - Method invocation
- Class_Initialize automatic execution on instantiation
- Class_Terminate automatic execution on destruction

### Example
```vb6
Class Person
    Private m_Name As String
    Private m_Age As Integer
    
    Public Sub Class_Initialize()
        m_Name = "Unknown"
        m_Age = 0
    End Sub
    
    Public Property Get Name() As String
        Name = m_Name
    End Property
    
    Public Property Let Name(newName As String)
        m_Name = newName
    End Property
    
    Public Sub Greet()
        Print "Hello, my name is", m_Name
    End Sub
End Class
```

---

## 2. PROPERTY PROCEDURES

### AST Enhancements
- PropertyDefinition with PROP_GET, PROP_LET, PROP_SET types
- Visibility modifiers (Public/Private/Friend)
- Default property support
- Parameter support for indexed properties

### Parsing
- Property Get - Read accessor
- Property Let - Write accessor for value types
- Property Set - Write accessor for object types
- Property parameters and return types
- Property body statement parsing

### Runtime Framework
- `is_property_accessor()` - Checks if identifier is a property
- `call_property_get()` - Executes property getter
- `call_property_let()` - Executes property setter
- `call_property_set()` - Executes property object assignment

### Example
```vb6
Public Property Get Value() As Integer
    Value = m_value
End Property

Public Property Let Value(newValue As Integer)
    m_value = newValue
End Property
```

---

## 3. OOP KEYWORDS

### Friend Visibility
- Module-level visibility between project files
- Friend methods and variables
- Visibility checking infrastructure

### Implements Interface
- Interface name tracking in ClassDefinition
- Multiple interface implementation support
- Polymorphic method support preparation

### WithEvents
- Event-driven object declaration
- `with_events` flag in VariableDefinition
- Event handler stub generation preparation
- Event subscription infrastructure

### Example
```vb6
Friend Sub SharedMethod()
    ' Accessible within project
End Sub

Class MyClass
    Implements IInterface
    
    Dim WithEvents eventSource As EventClass
End Class
```

---

## 4. FILE MODE KEYWORDS

### Enhanced Open Statement
- **Binary** - Byte-level file access
- **Random** - Record-oriented access; current `Put`/`Get` uses fixed 128-byte string records
- **Access Read** - Read-only access
- **Access Write** - Write-only access
- **Access Read Write** - Full access
- **Lock Shared / Read / Write / Read Write** - Recognized syntax; platform file-lock enforcement is not implemented
- **Len=** - Recognized record-length syntax; do not rely on it changing the current `Put`/`Get` record size

### Implementation Details
- OpenStatement enhanced with mode, access_mode, lock_mode fields
- File metadata storage in file_modes Dictionary
- Proper FileAccess mode mapping
- `Put`/`Get` currently use 128-byte record offsets and read 128 bytes
- Lock mode recognition (enforcement requires platform-specific APIs)

### Example
```vb6
' Binary mode with read access
Open "data.bin" For Binary Access Read As #1

' Random mode: current Put/Get record offsets are 128 bytes
Open "records.dat" For Random Access Read Write As #2

' Lock syntax is parsed, but does not enforce an OS lock
Open "shared.txt" For Input Lock Shared As #3
```

---

## 5. DECLARE/FFI INFRASTRUCTURE

### DeclareStatement Enhancements
- **Lib** - Library name specification
- **Alias** - External function name
- **ByVal** - Pass by value
- **ByRef** - Pass by reference
- **Cdecl** - C calling convention (vs stdcall default)
- Parameter type tracking
- Return type specification

### Runtime FFI Support
- `load_library()` - Dynamic library loading (dlopen/LoadLibrary)
- `get_function_address()` - Function pointer resolution (dlsym)
- `call_ffi_function()` - FFI function invocation framework
- Library handle caching
- Platform-specific library path resolution

### Parsing
- Full Declare statement parsing
- Parameter list with ByVal/ByRef
- Calling convention specification
- Alias support for renamed functions

### Example
```vb6
' Linux C library
Declare Function strlen Lib "libc.so.6" (ByVal str As String) As Long

' Windows API with alias
Declare Function MessageBox Lib "user32.dll" Alias "MessageBoxA" _
    (ByVal hwnd As Long, ByVal text As String, _
     ByVal caption As String, ByVal type As Long) As Long

' Cdecl calling convention
Declare Function printf Lib "libc.so.6" Cdecl _
    (ByVal format As String) As Long
```

---

## 6. ADDITIONAL ENHANCEMENTS

### Visibility Enum
- Moved before SubDefinition for proper compilation order
- VIS_PUBLIC, VIS_PRIVATE, VIS_DIM, VIS_FRIEND
- Used throughout AST for access control

### SubDefinition Enhancements
- Added visibility field
- Proper constructor initialization
- Used in class methods

### VariableDefinition Enhancements
- with_events flag for event handling
- is_static flag for static variables
- default_value for initialization
- Visibility support

---

## FILES MODIFIED

### Core Infrastructure
1. **src/visual_gasic_ast.h**
   - Enhanced ClassDefinition with Implements, visibility, constructors
   - Enhanced PropertyDefinition with visibility and default property
   - Enhanced OpenStatement with Binary, Random, Access, Lock modes
   - Enhanced DeclareStatement with ByVal/ByRef and Cdecl
   - Added visibility to SubDefinition
   - Enhanced VariableDefinition with WithEvents and static

2. **src/visual_gasic_instance.h**
   - Added class_registry for class metadata
   - Added object_instances for runtime objects
   - Added next_object_id for unique IDs
   - Added loaded_libraries for DLL handles
   - Added declared_functions for FFI registry
   - Added file_modes for enhanced file tracking
   - Added 15+ new method declarations

3. **src/visual_gasic_instance.cpp**
   - Initialize class registry and FFI infrastructure
   - Register classes and declares on construction
   - Enhanced Open statement with all file modes

### New Implementation Files
4. **src/visual_gasic_instance_class.cpp** (NEW)
   - instantiate_class() - Object creation
   - execute_class_method() - Method execution
   - get/set_object_member() - Property access
   - call_object_method() - Method invocation
   - Property accessor stubs
   - FFI infrastructure (load_library, call_ffi_function)
   - Class registration

### Parsing
5. **src/visual_gasic_parser.cpp**
   - Complete class body parsing with members, methods, properties
   - Implements statement recognition
   - Friend visibility parsing
   - WithEvents support in member declarations
   - Enhanced Open statement parsing (Binary, Random, Access, Lock, Len)
   - Enhanced Declare parsing (ByVal/ByRef, Cdecl)

### Expression Evaluation
6. **src/visual_gasic_expression_evaluator.cpp**
   - Enhanced New expression to support custom classes

---

## TEST FILES CREATED

The historical `examples/test_*.vg` paths previously listed here no longer exist.
Current fixtures in `test_proj/test_suite/` include `test_class_basic.vg`,
`test_random_record_io.vg`, `test_declare_ffi.vg`, `test_interface_block.vg`,
`test_withevents.vg` and `test_raise_event.vg`.

---

## COMPILATION STATUS

Build results are specific to a revision and platform. Run the current build and tests rather than assuming this historical summary describes their status.

---

## FEATURE COMPLETENESS

### ✅ Fully Operational

Individual class creation, event declaration and invocation, interface, file I/O and FFI paths have
regression tests. The event fixture checks invocation without a crash, not delivery to a receiver. This is not a blanket claim of complete VB6 compatibility.
Examples include `test_class_basic.vg`, `test_raise_event.vg`,
`test_interface_block.vg`, `test_random_record_io.vg` and `test_declare_ffi.vg`
in `test_proj/test_suite/`.

### ⚙️ Runtime Framework in Place

- `New`, class methods and property procedures have runtime support; verify the
  particular form of property or class behavior needed by an application.
- `Event`/`RaiseEvent` and explicit signal connections are supported. The
  `WithEvents` fixture checks declaration and assignment, not automatic event
  subscription.
- `Declare` invokes native functions; the Linux `strlen` fixture exercises one
  ByVal string case. It does not establish support for all FFI signatures.
- Same-file `Implements` checks supported method names and warns about missing
  methods; cross-file checks are more limited.

### 📋 Ready for Enhancement

- Enforced platform file locking; current `Put`/`Get` record handling uses
  128-byte offsets, not arbitrary `Len=` sizes.
- `Declare` array parameters and `Event` array parameter semantics, among the
  deferred items in [Known Issues](../KNOWN_ISSUES.md).

---

## NEXT STEPS (Optional Enhancements)

Consult [Known Issues](../KNOWN_ISSUES.md) for the current open list and test
specific compatibility requirements against the current runtime.

---

## SUMMARY

VisualGasic provides tested subsets of VB6-style classes, properties, events,
file I/O and native declarations. See the fixtures and limitations above before
assuming a particular VB6 program or external signature is supported.

---

## 7. COM-STYLE OBJECT CLASSES

Four new C++ classes registered with Godot ClassDB, emulating common VB6/VBScript COM objects.

### VGCollection
- 1-based ordered collection with optional string keys
- Methods: `Add`, `Remove`, `Item`, `Count`, `HasKey`, `Clear`, `ToArray`
- ProgIDs: `VB6.Collection`, `VBA.Collection`
- Instantiation: `Dim col As New Collection` or `CreateObject("VB6.Collection")`

### VGRegEx + VGRegExMatch
- VBScript.RegExp emulation wrapping Godot PCRE2-based RegEx engine
- Properties: `Pattern`, `Global`, `IgnoreCase`
- Methods: `Test`, `Execute`, `Replace`
- ProgID: `VBScript.RegExp`

### VGHttpRequest
- MSXML2.XMLHTTP emulation wrapping Godot HTTPClient
- Methods: `open`, `setRequestHeader`, `send`
- Properties: `responseText`, `status`, `getAllResponseHeaders`
- ProgID: `MSXML2.XMLHTTP`

### VGTimer
- Poll-based timer control for periodic events
- Properties: `Interval` (ms), `Enabled`
- Also provides global `Timer()` function (seconds since midnight)

### Files Added
- `src/vg_collection.h` / `src/vg_collection.cpp`
- `src/vg_regex.h` / `src/vg_regex.cpp`
- `src/vg_http_request.h` / `src/vg_http_request.cpp`
- `src/vg_timer.h` / `src/vg_timer.cpp`
- All registered in `src/register_types.cpp`

---

## 8. VB6 GLOBAL OBJECTS

Three virtual global objects initialized as Dictionaries in the VisualGasicInstance constructor.

| Object | Key Properties |
|--------|---------------|
| **App** | Path, EXEName, Title, Major, Minor, Revision, PrevInstance, ProductName, CompanyName |
| **Screen** | Width, Height, TwipsPerPixelX, TwipsPerPixelY, MousePointer |
| **Err** | Number, Description, Source + Clear/Raise methods |

- Compiler fix: `app`, `screen`, `err` added to `non_local_names` so they resolve correctly.

---

## 9. GoSub/Return

Intra-procedure branching with return address stack:
- Compiled to `OP_GOSUB` and `OP_RETURN_GOSUB` bytecode opcodes
- Managed via `gosub_stack` (Vector<int>) in the bytecode VM
- GoSub no longer flagged as deprecated

---

## 10. FILE I/O BYTECODE OPCODES

Four new bytecode opcodes for compiled file I/O statements:
- `OP_PRINT_FILE` — `Print #n, expr`
- `OP_WRITE_FILE` — `Write #n, expr`
- `OP_INPUT_FILE` — `Input #n, var`
- `OP_LINE_INPUT_FILE` — `Line Input #n, var`

These complement the existing `Open`/`Close` statements and File Mode Keywords (Section 4).

---

## 11. USER-DEFINED TYPES — Enhanced
### Overview
User-Defined Types (`Type...End Type`) now support **fixed-length strings**, **strict member type checking**, and **IntelliSense autocomplete** for struct members.

### Fixed-Length Strings

Members can be declared with a fixed character width using `As String * N`:

```vb
Type CustomerRecord
    Name As String * 30       ' Always exactly 30 characters (space-padded)
    AccountCode As String * 8 ' Always exactly 8 characters
    Balance As Double
End Type
```

On assignment, values are **right-padded with spaces** if shorter, or **truncated** if longer:

```vb
Dim c As CustomerRecord
c.Name = "Alice"              ' Stored as "Alice                         " (30 chars)
c.AccountCode = "ABCDEFGHIJKL" ' Stored as "ABCDEFGH" (truncated to 8)
```

### Strict Member Type Checking

When assigning to a struct member, the value is **automatically coerced** to the declared type:

```vb
Type Point
    X As Integer
    Y As Integer
    Label As String
End Type

Dim p As Point
p.X = 3.14     ' Coerced to 3 (Integer)
p.Y = "42"     ' Coerced to 42 (Integer)
p.Label = 100  ' Coerced to "100" (String)
```

This matches VB6 behavior: type coercion on assignment, with error on incompatible types.

### IntelliSense for Struct Members

When typing `variableName.` where the variable was declared as a UDT, the editor shows autocomplete with all struct member names and their types. Works for variables declared with `Dim`, `Private`, `Public`, or `Static`.

### Infrastructure

| Layer | Implementation |
|-------|---------------|
| **AST** | `StructMember.fixed_length` stores the character width (0 = variable-length) |
| **Parser** | `parse_struct()` detects `As String * N` after type name |
| **ProtoBuilder** | Initializes fixed-length strings to N spaces; tags dict with `__vg_type__` |
| **assign_to_target** | Reads `__vg_type__` tag, coerces value to declared member type |
| **Language Server** | Parses `Dim x As TypeName` + `Type TypeName` for dot-completion |

---

## 12. FINANCIAL FUNCTIONS
All 13 VB6 financial functions, implemented as pure math with no external dependencies.

### Loan/Annuity Functions

| Function | Syntax | Description |
|----------|--------|-------------|
| **Pmt** | `Pmt(rate, nper, pv[, fv][, type])` | Periodic payment for a loan |
| **FV** | `FV(rate, nper, pmt[, pv][, type])` | Future value of an investment |
| **PV** | `PV(rate, nper, pmt[, fv][, type])` | Present value |
| **Rate** | `Rate(nper, pmt, pv[, fv][, type][, guess])` | Interest rate per period |
| **NPER** | `NPER(rate, pmt, pv[, fv][, type])` | Number of periods |
| **IPmt** | `IPmt(rate, per, nper, pv[, fv][, type])` | Interest portion of payment |
| **PPmt** | `PPmt(rate, per, nper, pv[, fv][, type])` | Principal portion of payment |

The `type` parameter: 0 = payment at end of period (default), 1 = payment at beginning.

### Investment Analysis Functions

| Function | Syntax | Description |
|----------|--------|-------------|
| **NPV** | `NPV(rate, values())` | Net present value |
| **IRR** | `IRR(values()[, guess])` | Internal rate of return (Newton-Raphson) |
| **MIRR** | `MIRR(values(), financeRate, reinvestRate)` | Modified internal rate of return |

### Depreciation Functions

| Function | Syntax | Description |
|----------|--------|-------------|
| **SLN** | `SLN(cost, salvage, life)` | Straight-line depreciation |
| **SYD** | `SYD(cost, salvage, life, period)` | Sum-of-years-digits depreciation |
| **DDB** | `DDB(cost, salvage, life, period[, factor])` | Double declining balance (default factor=2) |

### Example: Mortgage Calculator

```vb
' Monthly mortgage payment
Dim principal As Double = 250000
Dim annualRate As Double = 0.065
Dim years As Integer = 30

Dim monthlyRate As Double = annualRate / 12
Dim numPayments As Integer = years * 12

Dim payment As Double = Pmt(monthlyRate, numPayments, -principal)
Print "Monthly Payment: $" & FormatNumber(payment, 2)

' Break down first payment into interest and principal
Dim interestPart As Double = IPmt(monthlyRate, 1, numPayments, -principal)
Dim principalPart As Double = PPmt(monthlyRate, 1, numPayments, -principal)
Print "First Payment Interest: $" & FormatNumber(interestPart, 2)
Print "First Payment Principal: $" & FormatNumber(principalPart, 2)
```

### Example: Investment Analysis

```vb
' Evaluate a project investment
Dim cashFlows() As Double = {-100000, 25000, 35000, 40000, 30000, 20000}

Dim npvResult As Double = NPV(0.10, cashFlows)
Print "NPV at 10%: $" & FormatNumber(npvResult, 2)

Dim irrResult As Double = IRR(cashFlows)
Print "IRR: " & FormatPercent(irrResult, 2)

' Equipment depreciation
Dim cost As Double = 50000
Dim salvage As Double = 5000
Dim life As Double = 7

Print "Straight-line: $" & FormatNumber(SLN(cost, salvage, life), 2) & "/year"
Print "Year 1 SYD: $" & FormatNumber(SYD(cost, salvage, life, 1), 2)
Print "Year 1 DDB: $" & FormatNumber(DDB(cost, salvage, life, 1), 2)
```

---

---

---

---

## Alphabetical Index

*Quick-jump: [A](#index-a) · [C](#index-c) · [D](#index-d) · [E](#index-e) · [F](#index-f) · [G](#index-g) · [I](#index-i) · [L](#index-l) · [N](#index-n) · [O](#index-o) · [P](#index-p) · [R](#index-r) · [S](#index-s) · [U](#index-u) · [V](#index-v) · [W](#index-w)*


### A {#index-a}

- **ADDITIONAL ENHANCEMENTS** — [6. ADDITIONAL ENHANCEMENTS](#6-additional-enhancements)
- **AST Enhancements** — [AST Enhancements](#ast-enhancements)

### C {#index-c}

- **CLASS MODULES** — [1. CLASS MODULES](#1-class-modules)
- **COM-STYLE OBJECT CLASSES** — [7. COM-STYLE OBJECT CLASSES](#7-com-style-object-classes)
- **Core Infrastructure** — [Core Infrastructure](#core-infrastructure)

### D {#index-d}

- **DECLARE/FFI INFRASTRUCTURE** — [5. DECLARE/FFI INFRASTRUCTURE](#5-declareffi-infrastructure)
- **DeclareStatement Enhancements** — [DeclareStatement Enhancements](#declarestatement-enhancements)
- **Depreciation Functions** — [Depreciation Functions](#depreciation-functions)

### E {#index-e}

- **Enhanced Open Statement** — [Enhanced Open Statement](#enhanced-open-statement)
- **Example: Investment Analysis** — [Example: Investment Analysis](#example-investment-analysis)
- **Example: Mortgage Calculator** — [Example: Mortgage Calculator](#example-mortgage-calculator)
- **Expression Evaluation** — [Expression Evaluation](#expression-evaluation)

### F {#index-f}

- **FILE I/O BYTECODE OPCODES** — [10. FILE I/O BYTECODE OPCODES](#10-file-io-bytecode-opcodes)
- **FILE MODE KEYWORDS** — [4. FILE MODE KEYWORDS](#4-file-mode-keywords)
- **Files Added** — [Files Added](#files-added)
- **FINANCIAL FUNCTIONS** — [12. FINANCIAL FUNCTIONS](#12-financial-functions)
- **Fixed-Length Strings** — [Fixed-Length Strings](#fixed-length-strings)
- **Friend Visibility** — [Friend Visibility](#friend-visibility)
- **Fully Operational** — [Fully Operational](#fully-operational)

### G {#index-g}

- **GoSub/Return** — [9. GoSub/Return](#9-gosubreturn)

### I {#index-i}

- **Implementation Details** — [Implementation Details](#implementation-details)
- **Implements Interface** — [Implements Interface](#implements-interface)
- **Infrastructure** — [Infrastructure](#infrastructure)
- **IntelliSense for Struct Members** — [IntelliSense for Struct Members](#intellisense-for-struct-members)
- **Investment Analysis Functions** — [Investment Analysis Functions](#investment-analysis-functions)

### L {#index-l}

- **Loan/Annuity Functions** — [Loan/Annuity Functions](#loanannuity-functions)

### N {#index-n}

- **New Implementation Files** — [New Implementation Files](#new-implementation-files)
- **NEXT STEPS** — [NEXT STEPS (Optional Enhancements)](#next-steps-optional-enhancements)

### O {#index-o}

- **OOP KEYWORDS** — [3. OOP KEYWORDS](#3-oop-keywords)
- **Optional Enhancements** — [NEXT STEPS (Optional Enhancements)](#next-steps-optional-enhancements)

### P {#index-p}

- **Parsing** — [Parsing](#parsing)
- **PROPERTY PROCEDURES** — [2. PROPERTY PROCEDURES](#2-property-procedures)

### R {#index-r}

- **Ready for Enhancement** — [Ready for Enhancement](#ready-for-enhancement)
- **Runtime** — [Runtime](#runtime)
- **Runtime FFI Support** — [Runtime FFI Support](#runtime-ffi-support)
- **Runtime Framework** — [Runtime Framework](#runtime-framework)
- **Runtime Framework in Place** — [Runtime Framework in Place](#runtime-framework-in-place)

### S {#index-s}

- **Strict Member Type Checking** — [Strict Member Type Checking](#strict-member-type-checking)
- **SubDefinition Enhancements** — [SubDefinition Enhancements](#subdefinition-enhancements)

### U {#index-u}

- **USER-DEFINED TYPES — Enhanced** — [11. USER-DEFINED TYPES — Enhanced](#11-user-defined-types--enhanced)

### V {#index-v}

- **VariableDefinition Enhancements** — [VariableDefinition Enhancements](#variabledefinition-enhancements)
- **VB6 GLOBAL OBJECTS** — [8. VB6 GLOBAL OBJECTS](#8-vb6-global-objects)
- **VGCollection** — [VGCollection](#vgcollection)
- **VGHttpRequest** — [VGHttpRequest](#vghttprequest)
- **VGRegEx + VGRegExMatch** — [VGRegEx + VGRegExMatch](#vgregex-vgregexmatch)
- **VGTimer** — [VGTimer](#vgtimer)
- **Visibility Enum** — [Visibility Enum](#visibility-enum)

### W {#index-w}

- **WithEvents** — [WithEvents](#withevents)
