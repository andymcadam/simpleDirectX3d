# Simple Direct3D9 Maze Walkthrough (C)

This is a minimal Win32 + Direct3D9 example in plain C.

## Build (Developer Command Prompt for VS)

```bat
cl /nologo /W4 /EHsc main.c user32.lib gdi32.lib d3d9.lib
```

Then run:

```bat
main.exe
```

## Notes

- Uses no external assets; textures are generated procedurally at runtime.
- Renders a simple 3D maze with procedural gray stone walls and brown dirt floor.
- Hold left mouse button and drag to look around.
- Use W/A/S/D to walk around the maze.
- Draws a procedural star field in the night sky.
- Uses a directional light direction from above/side to project wall shadows onto the floor.
- Uses fixed-function Direct3D9 to keep the sample straightforward.
