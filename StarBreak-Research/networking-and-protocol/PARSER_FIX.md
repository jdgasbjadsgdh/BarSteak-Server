# Godot 4.7 parser fix

The previous build used this expression in `scripts/inventory_ui.gd`:

```gdscript
var is_repeated_key := event is InputEventKey and event.echo
```

Godot 4.7 rejects the inferred variable because `event` is declared as the
base `InputEvent` type. The fixed build first casts the event to
`InputEventKey`, explicitly declares the Boolean result, and uses typed casts
for mouse events as well.
