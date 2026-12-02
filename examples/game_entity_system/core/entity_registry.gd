class_name EntityRegistry
extends RefCounted

# Definitions are shared read-only by convention. Source metadata is copied.
var _definitions: Dictionary[StringName, EntityDesc] = {}
var _sources: Dictionary[StringName, Dictionary] = {}
var _last_error: Dictionary = {}

func register_entity(definition: EntityDesc, source: Dictionary = {}) -> Error:
    _last_error = {}
    var result := _validate_definition(definition, source)
    if result != OK:
        return result
    if _definitions.has(definition.id):
        return _duplicate_error(definition.id, _sources[definition.id], source)
    _definitions[definition.id] = definition
    _sources[definition.id] = source.duplicate(true)
    return OK

# Stage candidates independently; publish only when every entry is valid.
# Failure preserves both dictionaries and all existing definition identities.
func replace_catalog(entries: Array) -> Error:
    _last_error = {}
    var candidate := EntityRegistry.new()
    for index in entries.size():
        var entry: Variant = entries[index]
        if not entry is Dictionary:
            return _set_error(ERR_INVALID_PARAMETER, "Catalog entry must be a Dictionary", {
                "entry_index": index})
        var definition: Variant = entry.get("definition")
        var source: Variant = entry.get("source", {})
        if not definition is EntityDesc or not source is Dictionary:
            return _set_error(ERR_INVALID_PARAMETER, "Invalid definition or source", {
                "entry_index": index})
        var result := candidate.register_entity(definition, source)
        if result != OK:
            _last_error = candidate.get_last_error()
            _last_error["entry_index"] = index
            return result
    _definitions = candidate._definitions
    _sources = candidate._sources
    return OK

func get_entity(entity_id: StringName) -> EntityDesc:
    return _definitions.get(entity_id) as EntityDesc

# Missing ID and wrong kind return null. Use get_entity to distinguish them.
func get_item(entity_id: StringName) -> ItemDesc:
    return get_entity(entity_id) as ItemDesc

func get_npc(entity_id: StringName) -> NpcDesc:
    return get_entity(entity_id) as NpcDesc

func get_count() -> int:
    return _definitions.size()

func get_source(entity_id: StringName) -> Dictionary:
    var source: Dictionary = _sources.get(entity_id, {})
    return source.duplicate(true)

func get_last_error() -> Dictionary:
    return _last_error.duplicate(true)

func _validate_definition(definition: EntityDesc, source: Dictionary) -> Error:
    if definition == null or definition.id == &"":
        return _set_error(ERR_INVALID_PARAMETER, "Definition ID must be nonempty", {
            "source": source.duplicate(true)})
    return OK

func _duplicate_error(entity_id: StringName, existing: Dictionary,
        incoming: Dictionary) -> Error:
    return _set_error(ERR_ALREADY_EXISTS, "Duplicate entity ID", {
        "id": String(entity_id),
        "existing_source": existing.duplicate(true),
        "incoming_source": incoming.duplicate(true),
    })

func _set_error(code: Error, message: String, details: Dictionary) -> Error:
    _last_error = details
    _last_error["code"] = code
    _last_error["message"] = message
    return code
