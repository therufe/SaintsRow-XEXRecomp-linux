#pragma once
// DXGI names the shared renderer headers mention. The Vulkan path only needs the types to name them; HDR output
// goes through Vulkan's own colour space extension.
struct IDXGIFactory2;
struct IDXGIFactory4;
struct IDXGIAdapter1;
struct IDXGIOutput;
struct IDXGIOutput6;
struct IDXGISwapChain4;
struct ID3D12Device;
struct DXGI_OUTPUT_DESC1;
struct DXGI_SWAP_CHAIN_DESC1;
enum DXGI_COLOR_SPACE_TYPE : int;
