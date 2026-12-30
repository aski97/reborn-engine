# -----------------------------------------------------------------------------
# Modules: optional libraries on the engine, each asked for by the games that want it
# -----------------------------------------------------------------------------

# Each is a static library, Reborn::<Name>, with its tests. The engine never links one: what it
# needs is in the engine.
add_subdirectory(localization)
add_subdirectory(tilemap)
