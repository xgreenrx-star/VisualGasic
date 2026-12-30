# Saving and Loading Data

Handling files is essential for saving game progress, high scores, or configuration settings. Visual Gasic provides a robust set of File I/O commands inspired by classic BASIC.

## Basic File Operations

Visual Gasic uses **File Numbers** (1, 2, 3...) to identify open files. 

### Writing to a File

The following snippets belong in the same `.vg` script. These variables represent
saved game state; copy values to and from your player node as needed.

```basic
Dim playerScore As Integer
Dim playerName As String
Dim playerX As Single
Dim playerY As Single
```

To save data, use `Output` mode. Each value is written on its own line, so the
name in this simple format must not contain a line break.

```basic
Sub SaveGame()
    Dim f = FreeFile()
    Open "user://savegame.dat" For Output As f
    
    Print #f, playerScore
    Print #f, playerName
    Print #f, playerX
    Print #f, playerY
    
    Close f
End Sub
```

> **Note:** We use `user://` path prefix. This is a special Godot path that maps to a safe, writable directory on the player's device (e.g., AppData on Windows).

### Reading from a File

To load data, use `Input` mode.

```basic
Sub LoadGame()
    If Not FileAccess.file_exists("user://savegame.dat") Then Exit Sub

    Dim f = FreeFile()
    Open "user://savegame.dat" For Input As f

    Dim line As String
    Line Input #f, line
    playerScore = Val(line)
    Line Input #f, playerName
    Line Input #f, line
    playerX = Val(line)
    Line Input #f, line
    playerY = Val(line)

    Close f
End Sub
```

## Advanced: CSV and Structured Data

You can use loops to save a list of high scores. This is a line-oriented text
file, not CSV; values containing commas would need escaping in a CSV format.
Declare and populate `HighScores` before calling this routine.

```basic
Sub SaveHighScores()
    Dim f = FreeFile()
    Open "user://scores.txt" For Output As f
    
    For i = 0 To 9
        Print #f, HighScores(i)
    Next
    
    Close f
End Sub
```

## Using `FreeFile`

Hardcoding file numbers (like `1`) can lead to conflicts if you open multiple files. Use `FreeFile()` to get an available number.

```basic
Dim fileNum = FreeFile()
Open "user://data.txt" For Output As fileNum
' ...
Close fileNum
```
