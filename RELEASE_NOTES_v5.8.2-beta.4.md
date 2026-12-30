# VisualGasic 5.8.2 Beta 4

This public beta fixes runtime bugs in exception handling, lambdas, `GoSub`
and collections, and lets Godot's Attach Script dialog create `.vg` files. It
is not the stable VG6 release.

If you use 5.8.2 Beta 3, please upgrade.

## What's fixed

- **Exception details:** in `Try ... Catch ex`, `ex.Message`,
  `ex.Description` and `ex.Number` now hold the error. Before,
  `ex.Message` was empty.
- **Throw:** `Throw "text"` and `Throw New Exception("text")` raise error
  number 5 with that text. A bare `Throw` inside `Catch` re-raises the error
  being handled; it used to be a parse error. `Err.Raise` keeps its own number.
- **Lambda capture:** a lambda can use the parameters and local variables of
  the procedure that creates it, including after that procedure returns.
  Values are captured when the lambda is created.

  ```vb
  Function MakeAdder(n As Integer)
      Return Fn(x) x + n
  End Function

  Print MakeAdder(10)(5)   ' 15
  ```

- **GoSub:** `GoSub label` ... `Return` comes back to the statement after the
  `GoSub`.
- **Arrays:** `arr.Add value` appends, like `Append` and `push_back`.
- **Collections:** `For Each item In someCollection` visits every item.
- **TAU:** `TAU` (2 × `PI`) is a built-in constant. A variable you declare
  named `tau` still takes priority.
- **Attach Script:** Godot's Attach Script dialog accepts `.vg` paths.
  Before, it reported "Invalid extension".

The language reference and the Godot programming manual were also corrected
in many places where they described features inaccurately.

## Upgrading

Back up your project and close Godot before replacing the entire
`addons/visual_gasic/` folder. These fixes require the new native binaries.
Use the installer for your platform, or the Asset Library ZIP if you already
have Godot 4.6.1 or later. Offline installers and `SHA256SUMS` are also provided.

See [known limitations](https://github.com/xgreenrx-star/VisualGasic/blob/v5.8.2-beta.4/docs/KNOWN_ISSUES.md).
