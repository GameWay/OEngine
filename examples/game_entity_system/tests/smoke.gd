extends SceneTree

class RecordingTarget extends EntityEffectTarget:
    var effects: Array[StringName] = []

    func apply_effect(effect_id: StringName) -> void:
        effects.append(effect_id)

var _failures: int = 0
var _checks: int = 0

func _initialize() -> void:
    call_deferred("_run")

func _check(condition: bool, message: String) -> void:
    _checks += 1
    if not condition:
        _failures += 1
        push_error(message)

func _run() -> void:
    var rusty: ItemDesc = ItemsSwords.RustySword.new()
    var steel: ItemDesc = ItemsSwords.SteelSword.new()
    var fire: ItemDesc = ItemsSwords.FireSword.new()
    var blacksmith: NpcDesc = NpcsCity.Blacksmith.new()
    var guard: NpcDesc = NpcsCity.Guard.new()
    _check(rusty.id == &"item.rusty_sword" and rusty.damage == 10,
        "RustySword data")
    _check(steel.id == &"item.steel_sword" and steel.price == 150,
        "SteelSword data")
    _check(fire.id == &"item.fire_sword" and fire.damage == 70
        and is_equal_approx(fire.weight, 2.5), "FireSword data")
    _check(blacksmith.max_health == 200 and guard.max_health == 150,
        "Several NPC definitions in one thematic file")
    _check(fire is EntityDesc and blacksmith is EntityDesc,
        "Typed definition inheritance")

    # These are two references to one shared definition, not new descriptions.
    var first_definition: ItemDesc = fire
    var second_definition: ItemDesc = fire
    _check(first_definition == second_definition, "Shared definition identity")
    var first := ItemState.new()
    var second := ItemState.new()
    first.definition_id = fire.id
    second.definition_id = fire.id
    first.durability = 0.25
    first.quantity = 2
    first.upgrades.append(&"upgrade.sharp")
    _check(is_equal_approx(second.durability, 1.0) and second.quantity == 1,
        "Independent scalar instance state")
    _check(second.upgrades.is_empty(), "Independent upgrade arrays")
    _check(first.definition_id == second.definition_id,
        "Instances refer to the same stable definition ID")

    var target := RecordingTarget.new()
    rusty.on_hit(target)
    _check(target.effects.is_empty(), "Default hit has no effects")
    fire.on_hit(target)
    fire.on_hit(target)
    fire.on_hit(null)
    _check(target.effects == [&"burning", &"burning"],
        "Unique behavior applies effects to the target")
    _check(fire.id == &"item.fire_sword" and fire.damage == 70
        and fire.price == 1200 and is_equal_approx(fire.weight, 2.5),
        "Hit behavior does not alter shared definition data")
    print("STAGE1_SMOKE: %d checks, %d failures" % [_checks, _failures])
    quit(0 if _failures == 0 else 1)
