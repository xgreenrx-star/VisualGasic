# VisualGasic Modern Syntax - Quick Reference


## Table of Contents

- [Quick Comparison: Traditional vs Modern](#quick-comparison-traditional-vs-modern)
  - [Array Creation](#array-creation)
  - [Dictionary Creation](#dictionary-creation)
  - [Null Checking](#null-checking)
  - [Null-Safe Member Access](#null-safe-member-access)
  - [String Building](#string-building)
  - [Resource Management](#resource-management)
  - [Range Generation](#range-generation)
- [Modern Operators](#modern-operators)
- [Modern Keywords](#modern-keywords)
- [Type Aliases (Clear vs Confusing)](#type-aliases-clear-vs-confusing)
- [Status Legend](#status-legend)
- [Examples in One Place](#examples-in-one-place)
- [When to Use Modern Features](#when-to-use-modern-features)
  - [Use Array Literals When:](#use-array-literals-when)
  - [Use Dict Literals When:](#use-dict-literals-when)
  - [Use ?? When:](#use-when)
  - [Use ?. When:](#use-when)
  - [Use Using When:](#use-using-when)
  - [Use Ranges When:](#use-ranges-when)
  - [Use Classes When:](#use-classes-when)
  - [Use Functional Builtins When:](#use-functional-builtins-when)
- [Mixing Traditional and Modern](#mixing-traditional-and-modern)


## Table of Contents

- [Quick Comparison: Traditional vs Modern](#quick-comparison-traditional-vs-modern)
  - [Array Creation](#array-creation)
  - [Dictionary Creation](#dictionary-creation)
  - [Null Checking](#null-checking)
  - [Null-Safe Member Access](#null-safe-member-access)
  - [String Building](#string-building)
  - [Resource Management](#resource-management)
  - [Range Generation](#range-generation)
- [Modern Operators](#modern-operators)
- [Modern Keywords](#modern-keywords)
- [Type Aliases (Clear vs Confusing)](#type-aliases-clear-vs-confusing)
- [Status Legend](#status-legend)
- [Examples in One Place](#examples-in-one-place)
- [When to Use Modern Features](#when-to-use-modern-features)
  - [Use Array Literals When:](#use-array-literals-when)
  - [Use Dict Literals When:](#use-dict-literals-when)
  - [Use ?? When:](#use-when)
  - [Use ?. When:](#use-when)
  - [Use Using When:](#use-using-when)
  - [Use Ranges When:](#use-ranges-when)
  - [Use Classes When:](#use-classes-when)
  - [Use Functional Builtins When:](#use-functional-builtins-when)
- [Mixing Traditional and Modern](#mixing-traditional-and-modern)


## Table of Contents

- [Quick Comparison: Traditional vs Modern](#quick-comparison-traditional-vs-modern)
  - [Array Creation](#array-creation)
  - [Dictionary Creation](#dictionary-creation)
  - [Null Checking](#null-checking)
  - [Null-Safe Member Access](#null-safe-member-access)
  - [String Building](#string-building)
  - [Resource Management](#resource-management)
  - [Range Generation](#range-generation)
- [Modern Operators](#modern-operators)
- [Modern Keywords](#modern-keywords)
- [Type Aliases (Clear vs Confusing)](#type-aliases-clear-vs-confusing)
- [Status Legend](#status-legend)
- [Examples in One Place](#examples-in-one-place)
- [When to Use Modern Features](#when-to-use-modern-features)
  - [Use Array Literals When:](#use-array-literals-when)
  - [Use Dict Literals When:](#use-dict-literals-when)
  - [Use ?? When:](#use-when)
  - [Use ?. When:](#use-when)
  - [Use Using When:](#use-using-when)
  - [Use Ranges When:](#use-ranges-when)
  - [Use Classes When:](#use-classes-when)
  - [Use Functional Builtins When:](#use-functional-builtins-when)
- [Mixing Traditional and Modern](#mixing-traditional-and-modern)


## Table of Contents

- [Quick Comparison: Traditional vs Modern](#quick-comparison-traditional-vs-modern)
  - [Array Creation](#array-creation)
  - [Dictionary Creation](#dictionary-creation)
  - [Null Checking](#null-checking)
  - [Null-Safe Member Access](#null-safe-member-access)
  - [String Building](#string-building)
  - [Resource Management](#resource-management)
  - [Range Generation](#range-generation)
- [Modern Operators](#modern-operators)
- [Modern Keywords](#modern-keywords)
- [Type Aliases (Clear vs Confusing)](#type-aliases-clear-vs-confusing)
- [Status Legend](#status-legend)
- [Examples in One Place](#examples-in-one-place)
- [When to Use Modern Features](#when-to-use-modern-features)
  - [Use Array Literals When:](#use-array-literals-when)
  - [Use Dict Literals When:](#use-dict-literals-when)
  - [Use ?? When:](#use-when)
  - [Use ?. When:](#use-when)
  - [Use Using When:](#use-using-when)
  - [Use Ranges When:](#use-ranges-when)
  - [Use Classes When:](#use-classes-when)
  - [Use Functional Builtins When:](#use-functional-builtins-when)
- [Mixing Traditional and Modern](#mixing-traditional-and-modern)


## Quick Comparison: Traditional vs Modern

### Array Creation
```vb
' Traditional
Dim arr(4) As Integer
arr(0) = 1
arr(1) = 2
arr(2) = 3

' Modern ✅
Dim arr = [1, 2, 3]
```

### Dictionary Creation
```vb
' Traditional
Dim dict As Object
Set dict = CreateObject("Scripting.Dictionary")
dict.Add "name", "John"
dict.Add "age", 30

' Modern ✅
Dim dict = {"name": "John", "age": 30}
```

### Null Checking
```vb
' Traditional
If IsNull(value) Then
    result = "default"
Else
    result = value
End If

' Modern ✅
result = value ?? "default"
```

### Null-Safe Member Access
```vb
' Traditional
If Not IsNull(obj) Then
    If Not IsNull(obj.Property) Then
        value = obj.Property.SubProperty
    End If
End If

' Modern ✅
value = obj?.Property?.SubProperty
```

When converting a chained optional access with `CStr`, assign the result to a
variable first; directly calling `CStr(obj?.Property?.SubProperty)` can crash the
current runtime.

### String Building
```vb
' Traditional
Print "Hello, " & name & "! You are " & age & " years old."

' Modern ✅
Print $"Hello, {name}! You are {age} years old."
```

### Resource Management
```vb
' Traditional
Dim file
file = FileAccess.Open("user://data.txt", FileAccess.READ)
' ... use file ...
file.Close()  ' Must remember!

' Using ... End Using is not parsed. Close resources explicitly.
Dim inputFile = FileAccess.Open("user://data.txt", FileAccess.READ)
If Not IsNull(inputFile) Then
    ' ... use inputFile ...
    inputFile.Close()
End If
```

### Range Generation
```vb
' Traditional
Dim arr(9) As Integer
Dim i As Integer
For i = 1 To 10
    arr(i-1) = i
Next

' Inclusive Range builtin
Dim sequence = Range(1, 10)
Dim countdown = Range(10, 1, -1)
```

---

## Modern Operators

| Operator | Name | Example | Description |
|----------|------|---------|-------------|
| `??` | Null-coalescing | `x ?? y` | Returns x if not null, else y |
| `?.` | Elvis | `obj?.prop` | Safe navigation, returns null if obj is null |
| `=>` | Lambda arrow | `Lambda(a,b) => a+b` | Introduces a lambda expression body |
| `[...]` | Array literal | `[1, 2, 3]` | Creates array inline |
| `{...}` | Dict literal | `{"key": val}` | Creates dictionary inline |

The `..` range operator is not parsed. Use `Range(start, end[, step])` or a
`For...Next` loop instead. `Range` includes the end when reached; its default
step is `1`, so specify a negative step for descending sequences.

---

## Modern Keywords

| Keyword | Purpose | Example |
|---------|---------|---------|
| `Lambda` | Anonymous function | `Lambda(x) => x * 2` |
| `Fn` | Lambda shorthand | `Fn(x) x * x` |
| `Function` | Lambda (VB.NET style) | `Function(x) x * 3` |
| `Erase` | Clear/reset array | `Erase myArray` |
| `Class` | Define a class | `Class Person ... End Class` |
| `New` | Create instance | `Dim p = New Person` |
| `Property` | Property accessor | `Property Get/Let/Set` |
| `Map` | Transform array | `Map(arr, Fn(x) x*2)` |
| `Filter` | Filter array | `Filter(arr, Fn(x) x>0)` |
| `Reduce` | Fold array | `Reduce(arr, Fn(a,b) a+b, 0)` |
| `Int32` | Integer type annotation | `Dim x As Int32` |
| `Int64` | Integer type annotation | `Dim big As Int64` |
| `Float32` | Floating-point type annotation | `Dim f As Float32` |
| `Float64` | Floating-point type annotation | `Dim d As Float64` |
| `Bool` | Boolean type | `Dim flag As Bool` |

---

## Type Aliases (Clear vs Confusing)

| Modern spelling | VB6 spelling | Intended meaning |
|----------------|-----------------|------|
| `Int16` | `Integer` | Integer type name; check runtime behavior before relying on fixed-width overflow |
| `Int32` | `Long` | Integer type name |
| `Int64` | `LongLong` | Integer type name |
| `Float32` | `Single` | Floating-point type name |
| `Float64` | `Double` | Floating-point type name |
| `Bool` | `Boolean` | True/False |

These annotations do not by themselves guarantee VB6-style fixed-width overflow or single-precision storage. For example, current runtime values annotated `Int32` and `Float32` can retain a value above 32-bit signed range and double-precision digits, respectively.

---

## Status Legend

- ✅ **Fully working** - Parse, evaluate, execute
- ⚠️ **Partial** - Parse ready, runtime pending
- 🔜 **Planned** - Future implementation

---

## Examples in One Place

```vb
' Array and Dictionary Literals ✅
Dim numbers = [1, 2, 3, 4, 5]
Dim person = {"name": "Alice", "age": 25}

' Null Safety ✅
Dim safe = maybeNull ?? "default"
Dim value = obj?.Property?.Value

' Ranges ✅
Dim sequence = Range(1, 10)
Dim countdown = Range(10, 1, -1)

' String Interpolation ✅
Dim msg = $"Hello {name}, you are {age} years old"

' Resource Management: close explicitly
Dim inputFile = FileAccess.Open("user://data.txt", FileAccess.READ)
If Not IsNull(inputFile) Then
    Print inputFile.GetAsText()
    inputFile.Close()
End If

' Lambda Expressions ✅
Dim add = Lambda(a, b) => a + b
Dim square = Fn(x) x * x
Dim triple = Function(x) x * 3

' Block Lambdas ✅
Dim compute = Function(a, b)
    Dim result = a * b + a
    Return result
End Function

' Functional Programming ✅
Dim doubled = Map([1,2,3], Fn(x) x * 2)    ' [2, 4, 6]
Dim evens = Filter([1,2,3,4], Fn(x) x Mod 2 = 0)  ' [2, 4]
Dim sum = Reduce([1,2,3], Fn(a,b) a + b, 0)  ' 6
Dim hasEven = Any([1,2,3], Fn(x) x Mod 2 = 0)  ' True
Dim allPos = All([1,2,3], Fn(x) x > 0)  ' True
Dim first = Find([1,2,3], Fn(x) x > 1)  ' 2

' Short-Circuit IIf ✅
Dim result = IIf(x <> 0, 100 / x, 0)  ' Safe!

' Classes & Objects ✅
Class Person
    Public Name As String
    Sub Greet()
        Print "Hello, I'm " & Me.Name
    End Sub
End Class
Dim p = New Person
p.Name = "Alice"
p.Greet()

' Erase ✅
Dim myArray = [1, 2, 3]
Erase myArray

' Modern Types (keywords only) ⚠️
Dim count As Int32
Dim total As Int64
Dim price As Float32
```

---

## When to Use Modern Features

### Use Array Literals When:
- Creating small fixed arrays
- Initializing with known values
- Testing with sample data

### Use Dict Literals When:
- Creating configuration objects
- Returning multiple values
- Mock data for testing

### Use ?? When:
- Providing default values
- Handling optional parameters
- Database null checking

### Use ?. When:
- Accessing nested properties
- Working with optional objects
- Avoiding deep null checks

### Use Using When:

`Using ... End Using` is not currently parsed. Close resources explicitly; use `Try`/`Finally` when cleanup must also run after an error.

### Use Ranges When:
- Generating inclusive sequences with `Range(start, end[, step])`
- Iterating over a generated sequence with `For Each`

For array slicing, use `Slice(array, start, end)` instead.

### Use Classes When:
- Encapsulating related data and behavior
- Creating reusable object templates
- Managing state per-instance
- Building game entities with custom logic

### Use Functional Builtins When:
- Transforming arrays (Map)
- Filtering data (Filter)
- Aggregating values (Reduce)
- Checking conditions (Any/All/Find)

---

## Mixing Traditional and Modern

You can mix both styles freely:

```vb
' Traditional Dim with modern literal
Dim arr(10) As Integer
Dim init = [0, 1, 2]

' Modern literal with traditional loop
Dim numbers = [1, 2, 3, 4, 5]
For i = 0 To UBound(numbers)
    Print numbers(i)
Next

' Traditional null check with modern operator
If Not IsNull(obj) Then
    value = obj.Property ?? "default"
End If
```

---

**Quick Start**: Try array literals and null-coalescing first - they're the easiest wins!

**Reference**: See [Language Reference](../VisualGasic_Language_Reference.md) for full documentation.

---

---

---

---

## Alphabetical Index

*Quick-jump: [A](#index-a) · [C](#index-c) · [D](#index-d) · [M](#index-m) · [N](#index-n) · [Q](#index-q) · [R](#index-r) · [S](#index-s) · [T](#index-t) · [U](#index-u) · [W](#index-w)*


### A {#index-a}

- **Array Creation** — [Array Creation](#array-creation)

### C {#index-c}

- **Clear vs Confusing** — [Type Aliases (Clear vs Confusing)](#type-aliases-clear-vs-confusing)

### D {#index-d}

- **Dictionary Creation** — [Dictionary Creation](#dictionary-creation)

### M {#index-m}

- **Mixing Traditional and Modern** — [Mixing Traditional and Modern](#mixing-traditional-and-modern)
- **Modern Keywords** — [Modern Keywords](#modern-keywords)
- **Modern Operators** — [Modern Operators](#modern-operators)

### N {#index-n}

- **Null Checking** — [Null Checking](#null-checking)
- **Null-Safe Member Access** — [Null-Safe Member Access](#null-safe-member-access)

### Q {#index-q}

- **Quick Comparison: Traditional vs Modern** — [Quick Comparison: Traditional vs Modern](#quick-comparison-traditional-vs-modern)

### R {#index-r}

- **Range Generation** — [Range Generation](#range-generation)
- **Resource Management** — [Resource Management](#resource-management)

### S {#index-s}

- **String Building** — [String Building](#string-building)

### T {#index-t}

- **Type Aliases** — [Type Aliases (Clear vs Confusing)](#type-aliases-clear-vs-confusing)

### U {#index-u}

- **Use ?. When:** — [Use ?. When:](#use-when)
- **Use ?? When:** — [Use ?? When:](#use-when)
- **Use Array Literals When:** — [Use Array Literals When:](#use-array-literals-when)
- **Use Classes When:** — [Use Classes When:](#use-classes-when)
- **Use Dict Literals When:** — [Use Dict Literals When:](#use-dict-literals-when)
- **Use Functional Builtins When:** — [Use Functional Builtins When:](#use-functional-builtins-when)
- **Use Ranges When:** — [Use Ranges When:](#use-ranges-when)
- **Use Using When:** — [Use Using When:](#use-using-when)

### W {#index-w}

- **When to Use Modern Features** — [When to Use Modern Features](#when-to-use-modern-features)
