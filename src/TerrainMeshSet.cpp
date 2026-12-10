#include "TerrainMeshSet.hpp"

using namespace godot;

void TerrainMeshSet::_bind_methods() {
	ClassDB::bind_method(D_METHOD("set_chunk_mesh", "coord", "mesh"), &TerrainMeshSet::set_chunk_mesh);
	ClassDB::bind_method(D_METHOD("get_chunk_mesh", "coord"), &TerrainMeshSet::get_chunk_mesh);
	ClassDB::bind_method(D_METHOD("has_chunk_mesh", "coord"), &TerrainMeshSet::has_chunk_mesh);
	ClassDB::bind_method(D_METHOD("remove_chunk_mesh", "coord"), &TerrainMeshSet::remove_chunk_mesh);
	ClassDB::bind_method(D_METHOD("get_chunk_coords"), &TerrainMeshSet::get_chunk_coords);

	ClassDB::bind_method(D_METHOD("get_entries"), &TerrainMeshSet::get_entries);
	ClassDB::bind_method(D_METHOD("set_entries", "entries"), &TerrainMeshSet::set_entries);
	ADD_PROPERTY(PropertyInfo(Variant::DICTIONARY, "entries", PROPERTY_HINT_NONE, "", PROPERTY_USAGE_DEFAULT),
			"set_entries", "get_entries");
}

void TerrainMeshSet::set_chunk_mesh(const Vector3i &coord, const Ref<Mesh> &mesh) {
	if (mesh.is_null()) {
		remove_chunk_mesh(coord);
		return;
	}
	entries[coord] = mesh;
	emit_changed();
}

Ref<Mesh> TerrainMeshSet::get_chunk_mesh(const Vector3i &coord) const {
	if (!entries.has(coord)) {
		return Ref<Mesh>();
	}
	return entries[coord];
}

bool TerrainMeshSet::has_chunk_mesh(const Vector3i &coord) const {
	return entries.has(coord);
}

void TerrainMeshSet::remove_chunk_mesh(const Vector3i &coord) {
	if (entries.erase(coord)) {
		emit_changed();
	}
}

Array TerrainMeshSet::get_chunk_coords() const {
	return entries.keys();
}

Dictionary TerrainMeshSet::get_entries() const {
	return entries;
}

void TerrainMeshSet::set_entries(const Dictionary &p_entries) {
	entries = p_entries;
	emit_changed();
}
