# Ember Plugin

A C++ GDExtension for Godot 4 that generates procedurally generated, streaming, voxel-based terrain. Voxel data is generated with 3D Perlin noise, meshed via the Transvoxel algorithm, supports runtime deformation (digging/building), and can optionally persist worlds/chunks to PostgreSQL.

This project doubles as a personal C++ learning exercise — the notes below capture the conventions used throughout the codebase for exposing C++ classes to Godot. For a full breakdown of the architecture, systems, and build tooling, see [docs/](docs/README.md).

## Rules
1. Always Add #pragma once as the first line header file.
2. C++ loves semi coolons and the end of code statements
3. A C++ class contains access modifiers (public, protected, private)
4. C++ needs two types of file - a header (.hpp) and a source file (.cpp)
5. To expose out class to the editor, inherit from a godot class
6. Always use the GDCLASS macro in the class you want to expose to Godot
7. Use "protected: static void_bind_methods()"
8. Use "ClassDB::bind_method()" to expose methods
9. Register your class inside "register_types.cpp"
10. Use ADD_PROPERTY macro to expose properties to Godot engine.


### Making a new method
1. Add the method to the header file.
2. Create bind_methods implementation.
3. Add method to the declaration file.
4. Bind the methods in bind_methods using ClassDB.
5. register the method in register_type.cpp.
6. run ```python setup.py``` #4 to compile.

