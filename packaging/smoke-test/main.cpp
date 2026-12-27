// Builds against the installed SDK: the umbrella header must compile, and the
// libraries behind terrain, reflection and scripting must link.
#include <Mofai.h>
#include <Runtime/Runtime.h>

struct Game : Mofai::RuntimeApplication { using RuntimeApplication::RuntimeApplication; };

int main(int argc, char** argv)
{
    Mofai::TerrainHeightfield terrain;
    Mofai::Reflection::NObject object;
    const bool ok = terrain.Resize(4, 4, 1.0f) && !object.IsKindOf("Missing") &&
        !Mofai::Scripting::ScriptEngine::GetBuildMetadataPath(".").empty();
    if (argc < 2)
        return ok ? 0 : 1;

    Game game(argv[1]);
    return game.Run() ? 0 : 1;
}
