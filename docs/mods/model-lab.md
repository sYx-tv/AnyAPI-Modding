# AnyModelLab (test tool)

Turns Blender exports into test parts so an artist can see a model in game. It is not in
the catalog.

- Drop `.glb` files (or `.obj` with its `.mtl`) into `<game>\AnyAPI and Modding\AnyModelLab\`
  and load a world. Each file is a part named after it, in the Miscellaneous category.
- Each model gets a `<name>.report.txt` beside it, with its size, cells, paint slots, ports
  and warnings.
- A sample part, **Sample Firebox**, is built in (`native/models/anymodellab/`). A file in
  the folder with the same name replaces it.
- Test parts are compass-sensor-class blocks (AnyLaser's route), with data ports where the
  model's `PORT` empties are. Part ids are `anymodellab_<file name>`. Everyone in a co-op
  game needs the same files.
- Existing parts: every part mesh (stock and mod-made) is exported to `AnyModelLab\export\` as
  `.glb`. An edited copy saved into `AnyModelLab\replace\` with the same name replaces that
  mesh at the next world load. See [editing an existing part](../development/part-models.md#editing-an-existing-part).
- Zombies: the stock looks are exported to `AnyModelLab\zombies\stock\` on start. An edited
  copy saved as `AnyModelLab\zombies\zombie_c_<anything>.glb` becomes a new zombie kind,
  with its stats in the `.txt` beside it. See [zombie looks](../development/part-models.md#zombie-looks).
- Experimental: Anymaker 0.2.0 / Steam build 26328453.

How to make models: [Part models from Blender](../development/part-models.md).
