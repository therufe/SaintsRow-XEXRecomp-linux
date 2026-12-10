// Anti-latency pacing and the Direct3D 12 pipeline precompilation, stubbed on Linux: frame generation brings its own
// pacing, and the Vulkan renderer builds pipelines as draws ask for them.
#include <algorithm>
#include <atomic>
#include <cstring>
#include <string>
#include <utility>
#include <vector>

#include "gpu/compiler.h"
#include "d3d/pipeline_list.h"
#include "d3d/renderer_common.h"
#include "common/settings.h"



// pipeline precompilation is the Direct3D 12 renderer's: on Linux the Vulkan renderer compiles as it draws
namespace gpu {

ListedProgress ListedPipelines() { return {}; }
void StartListedPipelines() {}
void QueueListed(const Shader&) {}
void ListPipelinesFor(ShaderTarget) {}
void RecordDraw(const RecordedDraw&) {}

}  // namespace gpu

bool sr::RayTracing() { return gpu::g_ray_tracing; }
