class_name ItemsSwords
extends EntityContainer

func _init() -> void:
    category = &"weapons.swords"

class RustySword extends ItemDesc:
    func _init() -> void:
        id = &"item.rusty_sword"
        display_name = "Ржавый меч"
        category = &"weapons.swords"
        damage = 10
        price = 25
        weight = 1.5

class SteelSword extends ItemDesc:
    func _init() -> void:
        id = &"item.steel_sword"
        display_name = "Стальной меч"
        category = &"weapons.swords"
        damage = 35
        price = 150
        weight = 2.0

class FireSword extends ItemDesc:
    func _init() -> void:
        id = &"item.fire_sword"
        display_name = "Огненный меч"
        category = &"weapons.swords"
        damage = 70
        price = 1200
        weight = 2.5

    func on_hit(target: EntityEffectTarget) -> void:
        if target != null:
            target.apply_effect(&"burning")
