#pragma once

#include "CoreMinimal.h"

#include "blocks.hpp"

class AActor;
class UWorld;

// Builds blocks, barriers and lights as one actor. Destroy it to take them all away.
AActor* Raise(UWorld& World, const concrete::Blocks& Blocks);
