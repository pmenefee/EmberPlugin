extends SceneTree

func _initialize() -> void:
	var generator_node = ClassDB.instantiate("WorldGeneratorNode")
	if generator_node == null:
		push_error("WorldGeneratorNode class not found.")
		quit(1)
		return

	var start_ms := Time.get_ticks_msec()

	for i in range(1000):
		var result: Dictionary = generator_node.call("generate_chunk_preview", "test_world", i % 16, i % 8, i % 4, i % 3)
		if not result.has("density_data") or not result.has("material_data"):
			push_error("generate_chunk_preview returned missing payload keys.")
			quit(1)
			return

		var density: PackedByteArray = result["density_data"]
		var material: PackedByteArray = result["material_data"]
		if density.size() != 64 or material.size() != 64:
			push_error("Unexpected payload size. density=%d material=%d" % [density.size(), material.size()])
			quit(1)
			return

	var elapsed_ms := Time.get_ticks_msec() - start_ms

	# Heuristic guard: if accidental recursion is introduced, this test usually hangs
	# or takes dramatically longer. Keep threshold generous for slower CI machines.
	if elapsed_ms > 3000:
		push_error("Potential recursion/performance regression. elapsed_ms=%d" % elapsed_ms)
		quit(1)
		return

	print("PASS: recursion regression test elapsed_ms=%d" % elapsed_ms)
	quit(0)
