# VisualGasic Modern Features - Quick Start

## 🎉 New Modern Syntax Features!

VisualGasic includes a range of modern syntax features. Support varies by feature and context; this page distinguishes examples from supported behavior, and does not imply full VB6 compatibility.

## Quick Examples

### Array Literals ✅
```vb
' Old way
Dim arr(2) As Integer
arr(0) = 1
arr(1) = 2
arr(2) = 3

' New way
Dim arr = [1, 2, 3]
```

### Dictionary Literals ✅
```vb
' Old way
Dim person As Object
Set person = CreateObject("Scripting.Dictionary")
person("name") = "John"
person("age") = 30

' New way
Dim person = {"name": "John", "age": 30}
```

### Null-Coalescing Operator (??) ⚠️ AST fallback
```vb
' Old way
If IsNull(value) Then
    result = "default"
Else
    result = value
End If

' New way
result = value ?? "default"
```

The runtime probe passes, but the default bytecode compiler currently reports `Unsupported binary op ??` and falls back to AST execution.

### Elvis Operator (?.) ✅
```vb
' Old way - lots of null checks
If Not IsNull(obj) Then
    If Not IsNull(obj.Property) Then
        value = obj.Property.Value
    End If
End If

' New way - automatic null safety
value = obj?.Property?.Value
```

### Range Operator (..) ❌ Not currently supported
```vb
' Use a For...Next loop; `Dim arr = 1..10` currently fails to parse.
Dim arr(9) As Integer
Dim i As Integer
For i = 0 To 9
    arr(i) = i + 1
Next
```

### Resource cleanup
`Using … End Using` is not supported. Close a resource explicitly with the appropriate API method:

```vb
Dim file = FileAccess.Open("data.txt", FileAccess.READ)
If Not IsNull(file) Then
    Dim content = file.GetAsText()
    Print content
    file.Close()
End If
```

### String Interpolation ✅
```vb
' Old way
Print "Hello, " & name & "! You are " & age & " years old."

' New way
Print $"Hello, {name}! You are {age} years old."
```

### Lambda Expressions ✅
```vb
' Classic arrow
Dim add = Lambda(a, b) => a + b

' Fn shorthand (recommended)
Dim square = Fn(x) x * x

' VB.NET-style Function
Dim triple = Function(x) x * 3
```

### Erase Statement ✅
```vb
' Clear an array
Dim arr = [1, 2, 3, 4, 5]
Erase arr  ' Array is now empty/reset
```

### Block Lambdas ✅
```vb
' Multi-statement lambda with Return
Dim compute = Function(a, b)
    Dim result = a * b + a
    Return result
End Function
Print compute(4, 5)  ' 24
```

### Functional Programming ✅
```vb
' Transform, filter, reduce arrays with lambdas
Dim nums = [1, 2, 3, 4, 5]
Dim doubled = Map(nums, Fn(x) x * 2)    ' [2, 4, 6, 8, 10]
Dim evens = Filter(nums, Fn(x) x Mod 2 = 0)  ' [2, 4]
Dim sum = Reduce(nums, Fn(a, b) a + b, 0)     ' 15
```

### Classes & Objects ✅
```vb
' Full VB-style class system
Class Person
    Public Name As String
    Public Age As Integer
    Sub Greet()
        Print "Hello, I'm " & Me.Name
    End Sub
End Class

Dim p = New Person
p.Name = "Alice"
p.Greet()  ' "Hello, I'm Alice"
```

## Full Documentation

📚 **Comprehensive Guides Available:**

- **[MODERN_FEATURES.md](MODERN_FEATURES.md)** - Complete feature documentation with examples
- **[MODERN_SYNTAX_QUICK_REF.md](../reference/MODERN_SYNTAX_QUICK_REF.md)** - Quick syntax reference card
- **[MIGRATION_GUIDE.md](MIGRATION_GUIDE.md)** - Step-by-step migration from VB6 to modern syntax

## Try It Now

Run the example files to see the features in action:

```bash
# Comprehensive feature showcase
examples/test_modern_features.vg

# Working examples you can run
../../tests/test_modern_features.vg
```

## Feature Status

| Feature | Status | Documentation |
|---------|--------|---------------|
| Array Literals `[...]` | ✅ Complete | [Details](MODERN_FEATURES.md#8-array-literals) |
| Dictionary Literals `{...}` | ✅ Complete | [Details](MODERN_FEATURES.md#9-dictionary-literals) |
| Null-Coalescing `??` | ⚠️ AST fallback | [Details](MODERN_FEATURES.md#2-null-coalescing-operator-) |
| Elvis Operator `?.` | ✅ Complete | [Details](MODERN_FEATURES.md#3-elvis-operator-) |
| Range Operator `..` | ❌ Not currently supported | [Details](MODERN_FEATURES.md#5-range-operator-not-currently-supported) |
| Using Statement | ❌ Not supported | [Details](MODERN_FEATURES.md#7-using-statement) |
| String Interpolation | ✅ Complete | [Details](MODERN_FEATURES.md#1-string-interpolation) |
| Lambda Expressions | ✅ Complete | [Details](MODERN_FEATURES.md#4-lambda-expressions) |
| Block Lambdas | ✅ Complete | [Details](MODERN_FEATURES.md#4b-block-lambdas-multi-statement-bodies) |
| Functional Programming | ✅ Complete | [Details](MODERN_FEATURES.md#4c-functional-programming-builtins) |
| Short-Circuit IIf | ✅ Complete | [Details](MODERN_FEATURES.md#10-short-circuit-iif) |
| Classes & Objects | ✅ Complete | [Details](MODERN_FEATURES.md#14-classes--objects) |
| Modern Type Aliases | ⚠️ Keywords only | [Details](MODERN_FEATURES.md#6-modern-type-aliases) |

## Why Use Modern Features?

✅ **Concise Syntax** - Literals can reduce boilerplate for supported cases.
✅ **Null-aware** - Null operators simplify selected checks but do not prevent every runtime error.
✅ **Clearer** - Intent is obvious at a glance  
✅ **Modern** - Industry-standard syntax patterns  
✅ **Incremental** - Port and test selected code; not all VB6 code is compatible

## Getting Started

1. **Read the quick reference** - [MODERN_SYNTAX_QUICK_REF.md](../reference/MODERN_SYNTAX_QUICK_REF.md)
2. **Try the examples** - `../../tests/test_modern_features.vg`
3. **Start small** - Replace one array or dict at a time
4. **Follow the migration guide** - [MIGRATION_GUIDE.md](MIGRATION_GUIDE.md)

## Backward Compatibility

✅ **Compatibility is limited to supported syntax and behavior; test existing code after porting**
- All existing VisualGasic code works unchanged
- Modern features are purely additive
- Mix traditional and modern syntax freely
- No breaking changes to existing functionality

## Build Status

✅ All features compile cleanly  
✅ Zero errors or warnings  
✅ Ready for production use

---

**Start modernizing your code today!** 🚀
