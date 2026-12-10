#pragma once

#include <godot_cpp/classes/mesh.hpp>
#include <godot_cpp/classes/resource.hpp>
#include <godot_cpp/core/class_db.hpp>
#include <godot_cpp/variant/array.hpp>
#include <godot_cpp/variant/dictionary.hpp>
#include <godot_cpp/variant/vector3i.hpp>

using namespace godot;

// The input of a Mesh Source: maps chunk coordinates (cx, cy, cz) to the authored
// mesh that is that chunk's surface.  Meshes are in chunk-local space
// (0..chunk_size on each axis).  Saveable as a .tres so it can be reused and
// versioned; the set of assigned coordinates also defines the terrain's bounds.
class TerrainMeshSet : public Resource {
	GDCLASS(TerrainMeshSet, Resource)

protected:
	static void _bind_methods();

private:
	// Vector3i chunk coordinate -> Mesh
	Dictionary entries;

public:
	void set_chunk_mesh(const Vector3i &coord, const Ref<Mesh> &mesh); // null mesh removes the entry
	Ref<Mesh> get_chunk_mesh(const Vector3i &coord) const;
	bool has_chunk_mesh(const Vector3i &coord) const;
	void remove_chunk_mesh(const Vector3i &coord);
	Array get_chunk_coords() const;

	Dictionary get_entries() const;
	void set_entries(const Dictionary &p_entries);
};
