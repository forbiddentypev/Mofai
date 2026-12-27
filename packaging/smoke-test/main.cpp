#include <Runtime/Runtime.h>
struct Game : Mofai::RuntimeApplication { using RuntimeApplication::RuntimeApplication; };
int main(int argc, char** argv) { Game game(argc > 1 ? argv[1] : ""); return game.Run() ? 0 : 1; }
