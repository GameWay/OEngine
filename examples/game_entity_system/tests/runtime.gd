extends SceneTree

var _failures: int = 0
var _checks: int = 0

func _initialize() -> void:
    call_deferred("_run")

func _check(condition: bool, message: String) -> void:
    _checks += 1
    if not condition:
        _failures += 1
        push_error(message)

func _expect_restore_error(record: Variant, registry: EntityRegistry,
        expected: Error, label: String) -> void:
    var result := ItemState.from_save_data(record, registry)
    _check(result["error"] == expected and result["state"] == null, label)
    _check(result["raw_record"] == record, label + ": raw record preserved")

func _run() -> void:
    var registry := EntityRegistry.new()
    _check(GameCatalog.initialize(registry) == OK and registry.get_count() == 5,
        "Explicit catalog builds all definitions")
    var fire := registry.get_item(&"item.fire_sword")
    _check(fire != null and fire == registry.get_item(&"item.fire_sword"),
        "Repeated lookup returns shared description")
    _check(registry.get_npc(&"npc.city.guard") != null, "Typed NPC access")
    _check(registry.get_item(&"npc.city.guard") == null
        and registry.get_npc(&"item.fire_sword") == null, "Wrong kind returns null")
    _check(registry.get_entity(&"item.absent") == null
        and registry.get_item(&"item.absent") == null, "Unknown ID returns null")

    var original_source := registry.get_source(fire.id)
    var modified_source := registry.get_source(fire.id)
    modified_source["path"] = "changed"
    _check(registry.get_source(fire.id) == original_source,
        "Returned source metadata cannot mutate registry")
    var duplicate := NpcDesc.new()
    duplicate.id = fire.id
    var incoming := {"path": "res://duplicate.gd", "class": "Duplicate"}
    _check(registry.register_entity(duplicate, incoming) == ERR_ALREADY_EXISTS,
        "Duplicate global ID across different kinds returns Error")
    var diagnostic := registry.get_last_error()
    _check(diagnostic["existing_source"] == original_source
        and diagnostic["incoming_source"] == incoming,
        "Duplicate diagnostic includes both sources")
    _check(registry.get_item(fire.id) == fire and registry.get_count() == 5,
        "Duplicate registration preserves original")
    diagnostic["existing_source"]["path"] = "changed"
    _check(registry.get_last_error()["existing_source"] == original_source,
        "Returned diagnostic is an independent copy")
    _check(registry.register_entity(null) == ERR_INVALID_PARAMETER,
        "Null definition rejected without assert")
    _check(registry.register_entity(ItemDesc.new()) == ERR_INVALID_PARAMETER,
        "Empty ID rejected without assert")

    var extra := ItemDesc.new()
    extra.id = &"item.extra"
    var extra_source := {"path": "res://extra.gd", "tags": ["original"]}
    _check(registry.register_entity(extra, extra_source) == OK, "Register new entity")
    extra_source["tags"].append("mutated")
    _check(registry.get_source(extra.id)["tags"] == ["original"],
        "Incoming nested source metadata is copied")

    var candidate := ItemsSwords.SteelSword.new()
    var candidate_duplicate := ItemsSwords.SteelSword.new()
    _check(registry.replace_catalog([
        {"definition": candidate, "source": {"path": "first"}},
        {"definition": candidate_duplicate, "source": {"path": "second"}},
    ]) == ERR_ALREADY_EXISTS, "Atomic rebuild rejects duplicate")
    _check(registry.get_count() == 6 and registry.get_item(fire.id) == fire
        and registry.get_item(extra.id) == extra,
        "Failed rebuild retains old catalog and object identities")
    diagnostic = registry.get_last_error()
    _check(diagnostic["entry_index"] == 1
        and diagnostic["existing_source"]["path"] == "first"
        and diagnostic["incoming_source"]["path"] == "second",
        "Atomic rebuild diagnostic identifies both candidate sources")
    _check(registry.replace_catalog([{"definition": candidate}, false]) == ERR_INVALID_PARAMETER
        and registry.get_count() == 6, "Malformed later entry preserves old catalog")
    _check(registry.replace_catalog([{"definition": "not an object"}]) == ERR_INVALID_PARAMETER,
        "Invalid definition kind rejected")
    _check(registry.replace_catalog([{"definition": candidate, "source": 3}])
        == ERR_INVALID_PARAMETER, "Invalid source kind rejected")
    _check(GameCatalog.initialize(null) == ERR_INVALID_PARAMETER, "Null bootstrap target")
    _check(GameCatalog.initialize(registry) == OK and registry.get_count() == 5,
        "Bootstrap replaces previous catalog")
    _check(GameCatalog.initialize(registry) == OK and registry.get_count() == 5
        and registry.get_last_error().is_empty(), "Repeated bootstrap does not duplicate entries")

    var state := ItemState.new()
    state.definition_id = &"item.fire_sword"
    state.quantity = 3
    state.durability = 0.375
    state.upgrades.append(&"upgrade.sharp")
    var record := state.to_save_data()
    var json_text := JSON.stringify(record)
    var parsed: Variant = JSON.parse_string(json_text)
    var restored := ItemState.from_save_data(parsed, registry)
    _check(restored["error"] == OK and restored["state"] is ItemState,
        "Real JSON roundtrip accepted")
    var restored_state: ItemState = restored["state"]
    _check(restored_state.definition_id == state.definition_id
        and restored_state.quantity == 3
        and is_equal_approx(restored_state.durability, 0.375)
        and restored_state.upgrades == state.upgrades, "JSON roundtrip preserves values")
    restored_state.upgrades.append(&"upgrade.second")
    _check(state.upgrades == [&"upgrade.sharp"]
        and parsed["upgrades"] == ["upgrade.sharp"], "Loaded state arrays are independent")
    var other := ItemState.from_save_data(parsed, registry)
    restored_state.durability = 0.0
    _check(is_equal_approx(other["state"].durability, 0.375),
        "Repeated restoration creates independent states")
    _check(registry.get_item(state.definition_id).damage == 70,
        "State mutations do not alter shared description")

    _expect_restore_error(null, registry, ERR_INVALID_DATA, "Null record")
    _expect_restore_error([], registry, ERR_INVALID_DATA, "Array instead of record")
    _expect_restore_error(record, null, ERR_INVALID_PARAMETER, "Missing registry")
    var bad := record.duplicate(true)
    bad["schema_version"] = 2
    bad["future_data"] = {"nested": [1, 2, 3]}
    _expect_restore_error(bad, registry, ERR_UNAVAILABLE, "Unknown version")
    var failed := ItemState.from_save_data(bad, registry)
    failed["raw_record"]["future_data"]["nested"].append(4)
    _check(bad["future_data"]["nested"] == [1, 2, 3],
        "Preserved failure record is a deep copy")
    bad = record.duplicate(true)
    bad["definition_id"] = "item.removed"
    _expect_restore_error(bad, registry, ERR_DOES_NOT_EXIST, "Unknown definition ID")
    bad["definition_id"] = "npc.city.guard"
    _expect_restore_error(bad, registry, ERR_INVALID_DATA, "NPC ID in item record")
    for value in ["1", true, 1.5, INF, NAN]:
        bad = record.duplicate(true)
        bad["schema_version"] = value
        var result := ItemState.from_save_data(bad, registry)
        _check(result["error"] == ERR_INVALID_DATA, "Invalid version type or value")
    for value in [0, -1, 0.5, "3", true, INF, NAN, 9007199254740992]:
        bad = record.duplicate(true)
        bad["quantity"] = value
        _check(ItemState.from_save_data(bad, registry)["error"] == ERR_INVALID_DATA,
            "Invalid quantity type or range")
    for value in [-0.1, 1.1, "0.5", true, INF, NAN]:
        bad = record.duplicate(true)
        bad["durability"] = value
        _check(ItemState.from_save_data(bad, registry)["error"] == ERR_INVALID_DATA,
            "Invalid durability type or range")
    for value in ["", 7, &"item.fire_sword"]:
        bad = record.duplicate(true)
        bad["definition_id"] = value
        _check(ItemState.from_save_data(bad, registry)["error"] == ERR_INVALID_DATA,
            "Definition ID must be a nonempty JSON string")
    for value in ["not an array", [""], [3], [true]]:
        bad = record.duplicate(true)
        bad["upgrades"] = value
        _check(ItemState.from_save_data(bad, registry)["error"] == ERR_INVALID_DATA,
            "Malformed upgrade list")
    bad = record.duplicate(true)
    bad.erase("quantity")
    _expect_restore_error(bad, registry, ERR_INVALID_DATA, "Missing required field")
    bad = record.duplicate(true)
    bad["unrecognized"] = {"keep": ["all", "data"]}
    _expect_restore_error(bad, registry, ERR_INVALID_DATA, "Unknown field retained instead of discarded")
    for value in [0.0, 1.0]:
        var valid := record.duplicate(true)
        valid["durability"] = value
        valid["quantity"] = 1.0
        _check(ItemState.from_save_data(valid, registry)["error"] == OK,
            "Boundary durability and integral JSON float accepted")
    _check(registry.replace_catalog([]) == OK and registry.get_count() == 0,
        "Explicit empty catalog clears all definitions")
    print("STAGE2_RUNTIME: %d checks, %d failures" % [_checks, _failures])
    quit(0 if _failures == 0 else 1)
