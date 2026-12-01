extends SceneTree


func _initialize() -> void:
	var scene := load("res://material_scene.tscn") as PackedScene
	assert(scene != null)
	var instance := scene.instantiate() as MeshInstance3D
	var material := instance.material_override
	scene = null
	for attempt in 3:
		scene = load("res://material_scene.tscn") as PackedScene
		assert(scene != null, "Cannot reload scene with cached material")
		var copy := scene.instantiate() as MeshInstance3D
		assert(copy.material_override == material)
		assert(is_equal_approx(material.roughness, 0.5))
		copy.free()
		scene = null
	instance.free()

	var resource := load("res://embedded_scene.tres")
	assert(resource != null)
	var embedded := resource.get_meta("scene") as PackedScene
	assert(embedded != null)
	resource = null
	for attempt in 3:
		resource = load("res://embedded_scene.tres")
		assert(resource != null, "Cannot reload cached embedded scene")
		assert(resource.get_meta("scene") == embedded)
		var copy := embedded.instantiate()
		assert(copy.get_meta("value") == 42)
		assert(copy.get_child_count() == 1)
		assert(copy.get_child(0).get_meta("value") == 17)
		copy.free()
		resource = null
	print("CACHED_SCENE_LOADING_OK: material and embedded scene, 3 reloads each")
	quit()
