#pragma once

#include "CoreMinimal.h"

class UEdGraph;

// Places the nodes of a generated graph so a person can read it in the editor. The exec nodes go
// left to right in exec order; the second exec output of a node (Branch false, Cast Failed) starts
// a new row below. The pure nodes that feed a node are stacked under it, their own inputs further
// left. Positions do not change what the graph does.
namespace ExplosivesHandlerLayout
{
void Arrange(UEdGraph* Graph);
}
