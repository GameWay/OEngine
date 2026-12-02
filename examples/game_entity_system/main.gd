extends Node

func _ready() -> void:
    var registry := EntityRegistry.new()
    var result := GameCatalog.initialize(registry)
    if result != OK:
        printerr("Cannot initialize catalog: ", registry.get_last_error())
        get_tree().quit(1)
        return
    var fire_sword: ItemDesc = registry.get_item(&"item.fire_sword")
    var state := ItemState.new()
    state.definition_id = fire_sword.id
    state.durability = 0.75
    var record: Variant = JSON.parse_string(JSON.stringify(state.to_save_data()))
    var restored := ItemState.from_save_data(record, registry)
    if restored["error"] != OK:
        printerr("Cannot restore item: ", restored["message"])
        get_tree().quit(1)
        return
    print("%s [%s]: damage=%d, price=%d" % [
        fire_sword.display_name, fire_sword.id, fire_sword.damage, fire_sword.price])
    print("Catalog: %d definitions; restored durability: %.2f" % [
        registry.get_count(), restored["state"].durability])
    get_tree().quit()
