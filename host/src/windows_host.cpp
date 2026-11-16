#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <shellapi.h>
#include <d3d11.h>
#include <d3dcompiler.h>
#include <dxgi.h>
#include <wrl/client.h>

#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <limits>
#include <sstream>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

// The bridge preserves the host's NULL macro around the reconstructed header.
#include "port/math_bridge.hpp"
#include "port/texture.hpp"

namespace {
using Microsoft::WRL::ComPtr;

struct Vertex {
    float position[3];
    float color[3];
};
static_assert(sizeof(Vertex) == 24, "Diagnostic vertex layout");

constexpr float kBackground[4] = {0.035f, 0.055f, 0.09f, 1.0f};
constexpr std::array<RwV3d, 8> kCube = {{
    {-1.0f,-1.0f,-1.0f}, {1.0f,-1.0f,-1.0f}, {1.0f,1.0f,-1.0f}, {-1.0f,1.0f,-1.0f},
    {-1.0f,-1.0f,1.0f}, {1.0f,-1.0f,1.0f}, {1.0f,1.0f,1.0f}, {-1.0f,1.0f,1.0f}
}};
constexpr std::array<std::uint16_t, 36> kIndices = {{
    0,2,1, 0,3,2, 4,5,6, 4,6,7, 0,1,5, 0,5,4,
    3,7,6, 3,6,2, 0,4,7, 0,7,3, 1,2,6, 1,6,5
}};

std::string HResultText(HRESULT value) {
    std::ostringstream out;
    out << "HRESULT 0x" << std::hex << static_cast<unsigned long>(value);
    return out.str();
}
void Check(HRESULT value, const char* operation) {
    if (FAILED(value)) throw std::runtime_error(std::string(operation) + ": " + HResultText(value));
}
std::string Utf8(const wchar_t* value) {
    const int count = WideCharToMultiByte(CP_UTF8, WC_ERR_INVALID_CHARS, value, -1, nullptr, 0, nullptr, nullptr);
    if (count <= 0) throw std::runtime_error("Converting adapter name to UTF-8 failed");
    std::vector<char> bytes(static_cast<std::size_t>(count));
    if (!WideCharToMultiByte(CP_UTF8, WC_ERR_INVALID_CHARS, value, -1, bytes.data(), count, nullptr, nullptr))
        throw std::runtime_error("Converting adapter name to UTF-8 failed");
    return bytes.data();
}
std::string JsonString(const std::string& value) {
    std::ostringstream out;
    out << '"';
    for (unsigned char c : value) {
        if (c == '"') out << "\\\"";
        else if (c == '\\') out << "\\\\";
        else if (c == '\n') out << "\\n";
        else if (c == '\r') out << "\\r";
        else if (c == '\t') out << "\\t";
        else if (c < 32) {
            const char digits[] = "0123456789abcdef";
            out << "\\u00" << digits[c >> 4] << digits[c & 15];
        } else out << static_cast<char>(c);
    }
    return out.str() + '"';
}

struct Report {
    bool passed = false;
    bool software = false;
    unsigned int featureLevel = 0;
    unsigned int width = 0, height = 0;
    unsigned int frames = 0;
    std::size_t coloredPixels = 0, changedPixels = 0;
    bool hasTexture = false;
    unsigned int textureWidth = 0, textureHeight = 0, textureFormat = 0;
    std::size_t comparedPixels = 0, mismatchedPixels = 0, transparentPixels = 0;
    std::string textureName;
    std::string adapter;
    std::string error;
    std::vector<std::string> checks;
};
void MakeParent(const std::filesystem::path& path) {
    if (path.has_parent_path()) std::filesystem::create_directories(path.parent_path());
}
void WriteReport(const std::filesystem::path& path, const Report& report) {
    if (path.empty()) return;
    MakeParent(path);
    std::ofstream out(path, std::ios::binary);
    if (!out) throw std::runtime_error("Opening JSON report failed");
    out << "{\n  \"milestone\": " << JsonString(report.hasTexture ?
            "GameCube texture decoding and native D3D11 display; no game boot" :
            "Windows matrix and D3D11 bootstrap; no game content") << ",\n"
        << "  \"passed\": " << (report.passed ? "true" : "false") << ",\n"
        << "  \"software_renderer\": " << (report.software ? "true" : "false") << ",\n"
        << "  \"adapter\": " << JsonString(report.adapter) << ",\n"
        << "  \"feature_level\": " << report.featureLevel << ",\n"
        << "  \"width\": " << report.width << ",\n  \"height\": " << report.height << ",\n"
        << "  \"frames\": " << report.frames << ",\n"
        << "  \"colored_pixels\": " << report.coloredPixels << ",\n"
        << "  \"changed_pixels\": " << report.changedPixels << ",\n"
        << "  \"texture_name\": " << JsonString(report.textureName) << ",\n"
        << "  \"texture_format\": " << report.textureFormat << ",\n"
        << "  \"texture_width\": " << report.textureWidth << ",\n"
        << "  \"texture_height\": " << report.textureHeight << ",\n"
        << "  \"compared_pixels\": " << report.comparedPixels << ",\n"
        << "  \"mismatched_pixels\": " << report.mismatchedPixels << ",\n"
        << "  \"transparent_pixels\": " << report.transparentPixels << ",\n"
        << "  \"error\": " << JsonString(report.error) << ",\n  \"checks\": [";
    for (std::size_t i = 0; i < report.checks.size(); ++i) {
        if (i) out << ',';
        out << "\n    " << JsonString(report.checks[i]);
    }
    out << "\n  ]\n}\n";
    if (!out) throw std::runtime_error("Writing JSON report failed");
}

struct Pixels {
    unsigned int width = 0, height = 0;
    std::vector<std::uint8_t> rgba;
};
void WriteBmp(const std::filesystem::path& path, const Pixels& pixels) {
    if (path.empty()) return;
    const std::uint64_t byteCount = static_cast<std::uint64_t>(pixels.width) * pixels.height * 4;
    if (!pixels.width || !pixels.height || byteCount != pixels.rgba.size() ||
        byteCount > std::numeric_limits<DWORD>::max() - sizeof(BITMAPFILEHEADER) - sizeof(BITMAPINFOHEADER))
        throw std::runtime_error("Invalid BMP dimensions");
    MakeParent(path);
    std::ofstream out(path, std::ios::binary);
    if (!out) throw std::runtime_error("Opening BMP capture failed");
    BITMAPFILEHEADER file = {};
    file.bfType = 0x4d42;
    file.bfOffBits = sizeof(BITMAPFILEHEADER) + sizeof(BITMAPINFOHEADER);
    file.bfSize = file.bfOffBits + static_cast<DWORD>(byteCount);
    BITMAPINFOHEADER info = {};
    info.biSize = sizeof(info);
    info.biWidth = static_cast<LONG>(pixels.width);
    info.biHeight = -static_cast<LONG>(pixels.height); // top-down rows
    info.biPlanes = 1;
    info.biBitCount = 32;
    info.biCompression = BI_RGB;
    info.biSizeImage = static_cast<DWORD>(byteCount);
    std::vector<std::uint8_t> bgra = pixels.rgba;
    for (std::size_t i = 0; i < bgra.size(); i += 4) std::swap(bgra[i], bgra[i+2]);
    out.write(reinterpret_cast<const char*>(&file), sizeof(file));
    out.write(reinterpret_cast<const char*>(&info), sizeof(info));
    out.write(reinterpret_cast<const char*>(bgra.data()), static_cast<std::streamsize>(bgra.size()));
    if (!out) throw std::runtime_error("Writing BMP capture failed");
}

class Renderer {
public:
    void Initialize(HWND window, unsigned int width, unsigned int height, bool forceWarp) {
        const D3D_FEATURE_LEVEL levels[] = { D3D_FEATURE_LEVEL_11_0, D3D_FEATURE_LEVEL_10_1, D3D_FEATURE_LEVEL_10_0 };
        const auto create = [&](D3D_DRIVER_TYPE driver) {
            return D3D11CreateDevice(nullptr, driver, nullptr, D3D11_CREATE_DEVICE_BGRA_SUPPORT,
                levels, static_cast<UINT>(std::size(levels)), D3D11_SDK_VERSION,
                device_.ReleaseAndGetAddressOf(), &featureLevel_, context_.ReleaseAndGetAddressOf());
        };
        HRESULT result = create(forceWarp ? D3D_DRIVER_TYPE_WARP : D3D_DRIVER_TYPE_HARDWARE);
        software_ = forceWarp;
        if (FAILED(result) && !forceWarp) { result = create(D3D_DRIVER_TYPE_WARP); software_ = true; }
        Check(result, "D3D11CreateDevice");
        ComPtr<IDXGIDevice> dxgiDevice;
        Check(device_.As(&dxgiDevice), "Query IDXGIDevice");
        ComPtr<IDXGIAdapter> adapter;
        Check(dxgiDevice->GetAdapter(&adapter), "Get DXGI adapter");
        DXGI_ADAPTER_DESC description = {};
        Check(adapter->GetDesc(&description), "Get adapter description");
        adapter_ = Utf8(description.Description);
        if (window) {
            ComPtr<IDXGIFactory> factory;
            Check(adapter->GetParent(IID_PPV_ARGS(&factory)), "Get DXGI factory");
            DXGI_SWAP_CHAIN_DESC desc = {};
            desc.BufferDesc.Width = width; desc.BufferDesc.Height = height;
            desc.BufferDesc.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
            desc.SampleDesc.Count = 1;
            desc.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT;
            desc.BufferCount = 1; desc.OutputWindow = window; desc.Windowed = TRUE;
            desc.SwapEffect = DXGI_SWAP_EFFECT_DISCARD;
            Check(factory->CreateSwapChain(device_.Get(), &desc, &swapChain_), "Create swap chain");
            Check(factory->MakeWindowAssociation(window, DXGI_MWA_NO_ALT_ENTER), "Set window association");
        }
        CreatePipeline();
        Resize(width, height);
    }
    bool Ready() const noexcept { return device_ && colorTarget_; }
    void Resize(unsigned int width, unsigned int height) {
        if (!width || !height || width > 16384 || height > 16384) throw std::runtime_error("Invalid renderer size");
        context_->OMSetRenderTargets(0, nullptr, nullptr);
        colorTarget_.Reset(); depthTarget_.Reset(); colorTexture_.Reset(); depthTexture_.Reset();
        if (swapChain_) {
            Check(swapChain_->ResizeBuffers(0, width, height, DXGI_FORMAT_UNKNOWN, 0), "Resize swap chain");
            Check(swapChain_->GetBuffer(0, IID_PPV_ARGS(&colorTexture_)), "Get swap-chain image");
        } else {
            D3D11_TEXTURE2D_DESC desc = {};
            desc.Width = width; desc.Height = height; desc.MipLevels = desc.ArraySize = 1;
            desc.Format = DXGI_FORMAT_R8G8B8A8_UNORM; desc.SampleDesc.Count = 1;
            desc.Usage = D3D11_USAGE_DEFAULT; desc.BindFlags = D3D11_BIND_RENDER_TARGET;
            Check(device_->CreateTexture2D(&desc, nullptr, &colorTexture_), "Create offscreen image");
        }
        Check(device_->CreateRenderTargetView(colorTexture_.Get(), nullptr, &colorTarget_), "Create color target");
        D3D11_TEXTURE2D_DESC depth = {};
        depth.Width = width; depth.Height = height; depth.MipLevels = depth.ArraySize = 1;
        depth.Format = DXGI_FORMAT_D24_UNORM_S8_UINT; depth.SampleDesc.Count = 1;
        depth.Usage = D3D11_USAGE_DEFAULT; depth.BindFlags = D3D11_BIND_DEPTH_STENCIL;
        Check(device_->CreateTexture2D(&depth, nullptr, &depthTexture_), "Create depth image");
        Check(device_->CreateDepthStencilView(depthTexture_.Get(), nullptr, &depthTarget_), "Create depth target");
        width_ = width; height_ = height;
    }
    void Draw(std::int32_t angle) {
        std::array<RwV3d, 8> transformed = {};
        RwMatrixTag model = {};
        UnitMatrix(&model);
        RotateY(&model, angle);
        RotateX(&model, angle / 2);
        CalcPoints(&model, kCube.data(), transformed.data(), static_cast<u32>(transformed.size()));
        std::array<Vertex, 8> vertices = {};
        const float aspect = static_cast<float>(width_) / static_cast<float>(height_);
        for (std::size_t i = 0; i < transformed.size(); ++i) {
            const auto& p = transformed[i];
            const float z = p.z + 5.0f;
            if (!std::isfinite(p.x) || !std::isfinite(p.y) || !std::isfinite(z) || z <= .1f)
                throw std::runtime_error("Ported matrix produced invalid diagnostic geometry");
            // This simple diagnostic camera is new host code, not the game's camera.
            vertices[i] = {{p.x * 1.8f / (z * aspect), p.y * 1.8f / z, (z-.1f)/9.9f},
                {(kCube[i].x+1.0f)*.4f+.15f, (kCube[i].y+1.0f)*.4f+.15f, (kCube[i].z+1.0f)*.4f+.15f}};
        }
        D3D11_MAPPED_SUBRESOURCE mapped = {};
        Check(context_->Map(vertexBuffer_.Get(), 0, D3D11_MAP_WRITE_DISCARD, 0, &mapped), "Map diagnostic vertices");
        std::memcpy(mapped.pData, vertices.data(), sizeof(vertices));
        context_->Unmap(vertexBuffer_.Get(), 0);
        const auto color = colorTarget_.Get();
        context_->OMSetRenderTargets(1, &color, depthTarget_.Get());
        context_->ClearRenderTargetView(color, kBackground);
        context_->ClearDepthStencilView(depthTarget_.Get(), D3D11_CLEAR_DEPTH | D3D11_CLEAR_STENCIL, 1.0f, 0);
        D3D11_VIEWPORT viewport = {0, 0, static_cast<float>(width_), static_cast<float>(height_), 0, 1};
        context_->RSSetViewports(1, &viewport);
        context_->RSSetState(rasterState_.Get());
        context_->OMSetDepthStencilState(depthState_.Get(), 0);
        context_->IASetInputLayout(inputLayout_.Get());
        context_->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
        const UINT stride = sizeof(Vertex), offset = 0;
        const auto buffer = vertexBuffer_.Get();
        context_->IASetVertexBuffers(0, 1, &buffer, &stride, &offset);
        context_->IASetIndexBuffer(indexBuffer_.Get(), DXGI_FORMAT_R16_UINT, 0);
        context_->VSSetShader(vertexShader_.Get(), nullptr, 0);
        context_->PSSetShader(pixelShader_.Get(), nullptr, 0);
        context_->DrawIndexed(static_cast<UINT>(kIndices.size()), 0, 0);
    }
    void SetTexture(const Pixels& image) {
        const auto bytes = static_cast<std::uint64_t>(image.width) * image.height * 4;
        if (!image.width || !image.height || image.width > 16384 || image.height > 16384 ||
            bytes != image.rgba.size())
            throw std::runtime_error("Invalid decoded texture dimensions");
        D3D11_TEXTURE2D_DESC texture = {};
        texture.Width = image.width; texture.Height = image.height;
        texture.MipLevels = texture.ArraySize = 1;
        texture.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
        texture.SampleDesc.Count = 1; texture.Usage = D3D11_USAGE_IMMUTABLE;
        texture.BindFlags = D3D11_BIND_SHADER_RESOURCE;
        D3D11_SUBRESOURCE_DATA data = {};
        data.pSysMem = image.rgba.data(); data.SysMemPitch = image.width * 4;
        Check(device_->CreateTexture2D(&texture, &data, &assetTexture_), "Upload decoded game texture");
        Check(device_->CreateShaderResourceView(assetTexture_.Get(), nullptr, &assetView_), "Create game texture view");
        textureWidth_ = image.width; textureHeight_ = image.height;
        CreateTexturePipeline();
    }
    void DrawTexture() {
        if (!assetView_) throw std::runtime_error("No decoded texture is loaded");
        const auto color = colorTarget_.Get();
        context_->OMSetRenderTargets(1, &color, nullptr);
        context_->ClearRenderTargetView(color, kBackground);
        // Integer viewport boundaries preserve aspect and give exact texel centers
        // when the output is the asset's native dimensions.
        unsigned int drawWidth = width_;
        unsigned int drawHeight = static_cast<unsigned int>(static_cast<std::uint64_t>(width_) * textureHeight_ / textureWidth_);
        if (drawHeight > height_) {
            drawHeight = height_;
            drawWidth = static_cast<unsigned int>(static_cast<std::uint64_t>(height_) * textureWidth_ / textureHeight_);
        }
        drawWidth = (std::max)(1u, drawWidth); drawHeight = (std::max)(1u, drawHeight);
        D3D11_VIEWPORT viewport = {
            static_cast<float>((width_ - drawWidth) / 2), static_cast<float>((height_ - drawHeight) / 2),
            static_cast<float>(drawWidth), static_cast<float>(drawHeight), 0, 1};
        context_->RSSetViewports(1, &viewport);
        context_->RSSetState(rasterState_.Get());
        context_->OMSetDepthStencilState(textureDepthState_.Get(), 0);
        context_->OMSetBlendState(nullptr, nullptr, 0xffffffffu);
        context_->IASetInputLayout(nullptr);
        context_->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
        context_->VSSetShader(textureVertexShader_.Get(), nullptr, 0);
        context_->PSSetShader(texturePixelShader_.Get(), nullptr, 0);
        const auto view = assetView_.Get();
        const auto sampler = textureSampler_.Get();
        context_->PSSetShaderResources(0, 1, &view);
        context_->PSSetSamplers(0, 1, &sampler);
        context_->Draw(6, 0);
    }
    Pixels ReadUploadedTexture() {
        if (!assetTexture_) throw std::runtime_error("No uploaded game texture");
        return ReadTexture(assetTexture_.Get(), textureWidth_, textureHeight_);
    }
    Pixels Readback() {
        return ReadTexture(colorTexture_.Get(), width_, height_);
    }
    Pixels ReadTexture(ID3D11Texture2D* texture, unsigned int width, unsigned int height) {
        D3D11_TEXTURE2D_DESC desc = {};
        texture->GetDesc(&desc);
        desc.Usage = D3D11_USAGE_STAGING; desc.BindFlags = 0;
        desc.CPUAccessFlags = D3D11_CPU_ACCESS_READ; desc.MiscFlags = 0;
        ComPtr<ID3D11Texture2D> staging;
        Check(device_->CreateTexture2D(&desc, nullptr, &staging), "Create readback image");
        Pixels result;
        result.width = width; result.height = height;
        result.rgba.resize(static_cast<std::size_t>(width) * height * 4);
        context_->CopyResource(staging.Get(), texture);
        D3D11_MAPPED_SUBRESOURCE mapped = {};
        Check(context_->Map(staging.Get(), 0, D3D11_MAP_READ, 0, &mapped), "Read GPU image");
        for (unsigned int y = 0; y < height; ++y)
            std::memcpy(result.rgba.data() + static_cast<std::size_t>(y)*width*4,
                static_cast<const std::uint8_t*>(mapped.pData) + static_cast<std::size_t>(y)*mapped.RowPitch,
                static_cast<std::size_t>(width)*4);
        context_->Unmap(staging.Get(), 0);
        return result;
    }
    void Present() {
        if (!swapChain_) return;
        const HRESULT result = swapChain_->Present(1, 0);
        if (result == DXGI_STATUS_OCCLUDED) Sleep(30);
        else Check(result, "Present");
    }
    Report Information() const {
        Report report;
        report.software = software_; report.adapter = adapter_;
        report.featureLevel = static_cast<unsigned int>(featureLevel_);
        report.width = width_; report.height = height_;
        return report;
    }
private:
    void CreateTexturePipeline() {
        const char shader[] =
            "struct P { float4 position:SV_POSITION; float2 uv:TEXCOORD; };"
            "P VSMain(uint id:SV_VertexID) {"
            " float2 pos[6] = {float2(-1,1),float2(1,1),float2(-1,-1),float2(-1,-1),float2(1,1),float2(1,-1)};"
            " float2 uv[6] = {float2(0,0),float2(1,0),float2(0,1),float2(0,1),float2(1,0),float2(1,1)};"
            " P p; p.position=float4(pos[id],0,1); p.uv=uv[id]; return p; }"
            "Texture2D image:register(t0); SamplerState pointSampler:register(s0);"
            "float4 PSMain(P p):SV_TARGET {"
            " uint2 cell=(uint2)p.position.xy/8;"
            " float bg=((cell.x+cell.y)&1) ? (192.0/255.0) : (64.0/255.0);"
            " float4 s=image.Sample(pointSampler,p.uv);"
            " return float4(s.rgb*s.a+bg*(1-s.a),1); }";
        const auto compile = [&](const char* entry, const char* target) {
            ComPtr<ID3DBlob> code, errors;
            const HRESULT result = D3DCompile(shader, sizeof(shader)-1, "port_texture", nullptr, nullptr,
                entry, target, D3DCOMPILE_ENABLE_STRICTNESS | D3DCOMPILE_OPTIMIZATION_LEVEL3, 0, &code, &errors);
            if (FAILED(result)) {
                const std::string detail = errors ? std::string(static_cast<const char*>(errors->GetBufferPointer()), errors->GetBufferSize()) : "";
                throw std::runtime_error(std::string("Compile texture shader: ") + detail + HResultText(result));
            }
            return code;
        };
        const auto vertex = compile("VSMain", "vs_4_0");
        const auto pixel = compile("PSMain", "ps_4_0");
        Check(device_->CreateVertexShader(vertex->GetBufferPointer(), vertex->GetBufferSize(), nullptr, &textureVertexShader_), "Create texture vertex shader");
        Check(device_->CreatePixelShader(pixel->GetBufferPointer(), pixel->GetBufferSize(), nullptr, &texturePixelShader_), "Create texture pixel shader");
        D3D11_SAMPLER_DESC sampler = {};
        sampler.Filter = D3D11_FILTER_MIN_MAG_MIP_POINT;
        sampler.AddressU = sampler.AddressV = sampler.AddressW = D3D11_TEXTURE_ADDRESS_CLAMP;
        sampler.ComparisonFunc = D3D11_COMPARISON_NEVER; sampler.MaxLOD = 0;
        Check(device_->CreateSamplerState(&sampler, &textureSampler_), "Create point sampler");
        D3D11_DEPTH_STENCIL_DESC depth = {};
        depth.DepthEnable = FALSE; depth.DepthWriteMask = D3D11_DEPTH_WRITE_MASK_ZERO;
        depth.DepthFunc = D3D11_COMPARISON_ALWAYS;
        Check(device_->CreateDepthStencilState(&depth, &textureDepthState_), "Create texture depth state");
    }
    void CreatePipeline() {
        const char shader[] =
            "struct V { float3 position:POSITION; float3 color:COLOR; };"
            "struct P { float4 position:SV_POSITION; float4 color:COLOR; };"
            "P VSMain(V v) { P p; p.position=float4(v.position,1); p.color=float4(v.color,1); return p; }"
            "float4 PSMain(P p):SV_TARGET { return p.color; }";
        const auto compile = [&](const char* entry, const char* target) {
            ComPtr<ID3DBlob> code, errors;
            const HRESULT result = D3DCompile(shader, sizeof(shader)-1, "port_diagnostic", nullptr, nullptr,
                entry, target, D3DCOMPILE_ENABLE_STRICTNESS | D3DCOMPILE_OPTIMIZATION_LEVEL3, 0, &code, &errors);
            if (FAILED(result)) {
                const std::string detail = errors ? std::string(static_cast<const char*>(errors->GetBufferPointer()), errors->GetBufferSize()) : "";
                throw std::runtime_error(std::string("Compile diagnostic shader: ") + detail + HResultText(result));
            }
            return code;
        };
        const auto vertex = compile("VSMain", "vs_4_0");
        const auto pixel = compile("PSMain", "ps_4_0");
        Check(device_->CreateVertexShader(vertex->GetBufferPointer(), vertex->GetBufferSize(), nullptr, &vertexShader_), "Create vertex shader");
        Check(device_->CreatePixelShader(pixel->GetBufferPointer(), pixel->GetBufferSize(), nullptr, &pixelShader_), "Create pixel shader");
        const D3D11_INPUT_ELEMENT_DESC elements[] = {
            {"POSITION",0,DXGI_FORMAT_R32G32B32_FLOAT,0,0,D3D11_INPUT_PER_VERTEX_DATA,0},
            {"COLOR",0,DXGI_FORMAT_R32G32B32_FLOAT,0,12,D3D11_INPUT_PER_VERTEX_DATA,0}
        };
        Check(device_->CreateInputLayout(elements, static_cast<UINT>(std::size(elements)),
            vertex->GetBufferPointer(), vertex->GetBufferSize(), &inputLayout_), "Create vertex layout");
        D3D11_BUFFER_DESC vertices = {};
        vertices.ByteWidth = sizeof(Vertex)*static_cast<UINT>(kCube.size()); vertices.Usage = D3D11_USAGE_DYNAMIC;
        vertices.BindFlags = D3D11_BIND_VERTEX_BUFFER; vertices.CPUAccessFlags = D3D11_CPU_ACCESS_WRITE;
        Check(device_->CreateBuffer(&vertices, nullptr, &vertexBuffer_), "Create vertex buffer");
        D3D11_BUFFER_DESC indices = {};
        indices.ByteWidth = sizeof(kIndices); indices.Usage = D3D11_USAGE_IMMUTABLE; indices.BindFlags = D3D11_BIND_INDEX_BUFFER;
        D3D11_SUBRESOURCE_DATA initial = {}; initial.pSysMem = kIndices.data();
        Check(device_->CreateBuffer(&indices, &initial, &indexBuffer_), "Create index buffer");
        D3D11_RASTERIZER_DESC raster = {};
        raster.FillMode = D3D11_FILL_SOLID; raster.CullMode = D3D11_CULL_NONE; raster.DepthClipEnable = TRUE;
        Check(device_->CreateRasterizerState(&raster, &rasterState_), "Create raster state");
        D3D11_DEPTH_STENCIL_DESC depth = {};
        depth.DepthEnable = TRUE; depth.DepthWriteMask = D3D11_DEPTH_WRITE_MASK_ALL; depth.DepthFunc = D3D11_COMPARISON_LESS;
        Check(device_->CreateDepthStencilState(&depth, &depthState_), "Create depth state");
    }
    ComPtr<ID3D11Device> device_;
    ComPtr<ID3D11DeviceContext> context_;
    ComPtr<IDXGISwapChain> swapChain_;
    ComPtr<ID3D11Texture2D> colorTexture_, depthTexture_;
    ComPtr<ID3D11Texture2D> assetTexture_;
    ComPtr<ID3D11ShaderResourceView> assetView_;
    ComPtr<ID3D11RenderTargetView> colorTarget_;
    ComPtr<ID3D11DepthStencilView> depthTarget_;
    ComPtr<ID3D11VertexShader> vertexShader_;
    ComPtr<ID3D11PixelShader> pixelShader_;
    ComPtr<ID3D11VertexShader> textureVertexShader_;
    ComPtr<ID3D11PixelShader> texturePixelShader_;
    ComPtr<ID3D11SamplerState> textureSampler_;
    ComPtr<ID3D11InputLayout> inputLayout_;
    ComPtr<ID3D11Buffer> vertexBuffer_, indexBuffer_;
    ComPtr<ID3D11RasterizerState> rasterState_;
    ComPtr<ID3D11DepthStencilState> depthState_;
    ComPtr<ID3D11DepthStencilState> textureDepthState_;
    D3D_FEATURE_LEVEL featureLevel_ = D3D_FEATURE_LEVEL_10_0;
    unsigned int width_ = 0, height_ = 0;
    unsigned int textureWidth_ = 0, textureHeight_ = 0;
    bool software_ = false;
    std::string adapter_;
};

struct Options {
    bool selfTest = false, textureSelfTest = false, warp = false;
    unsigned int frameLimit = 0;
    std::size_t textureIndex = 0;
    std::filesystem::path report, capture, texture;
};
Options ParseOptions() {
    int count = 0;
    wchar_t** raw = CommandLineToArgvW(GetCommandLineW(), &count);
    if (!raw) throw std::runtime_error("Reading command line failed");
    std::vector<std::wstring> args;
    try { for (int i = 1; i < count; ++i) args.emplace_back(raw[i]); }
    catch (...) { LocalFree(raw); throw; }
    LocalFree(raw);
    Options options;
    for (std::size_t i = 0; i < args.size(); ++i) {
        const auto& arg = args[i];
        if (arg == L"--self-test") options.selfTest = true;
        else if (arg == L"--texture-self-test") options.textureSelfTest = true;
        else if (arg == L"--warp") options.warp = true;
        else if (arg == L"--report" || arg == L"--capture" || arg == L"--frames" ||
                 arg == L"--texture" || arg == L"--texture-index") {
            if (++i == args.size()) throw std::runtime_error("An option value is missing");
            if (arg == L"--report") options.report = args[i];
            else if (arg == L"--capture") options.capture = args[i];
            else if (arg == L"--texture") options.texture = args[i];
            else {
                std::size_t used = 0;
                const unsigned long value = std::stoul(args[i], &used);
                if (used != args[i].size()) throw std::runtime_error("Invalid numeric option");
                if (arg == L"--texture-index") {
                    if (value > 4095) throw std::runtime_error("Invalid texture index");
                    options.textureIndex = static_cast<std::size_t>(value);
                } else {
                    if (value < 1 || value > 1000000) throw std::runtime_error("Invalid frame count");
                    options.frameLimit = static_cast<unsigned int>(value);
                }
            }
        } else throw std::runtime_error("Unknown option");
    }
    if (options.selfTest && (options.textureSelfTest || !options.texture.empty()))
        throw std::runtime_error("Choose the cube self-test or a texture mode");
    if (options.textureSelfTest && options.texture.empty())
        throw std::runtime_error("Texture self-test requires --texture <TXD>");
    if (options.textureIndex != 0 && options.texture.empty())
        throw std::runtime_error("Texture index requires --texture <TXD>");
    if (!options.report.empty() && options.report.extension() != L".json")
        throw std::runtime_error("Report must use a .json extension");
    if (!options.capture.empty() && options.capture.extension() != L".bmp")
        throw std::runtime_error("Capture must use a .bmp extension");
    if (!options.texture.empty()) {
        for (const auto& output : {options.report, options.capture}) {
            if (output.empty()) continue;
            if (std::filesystem::weakly_canonical(options.texture) == std::filesystem::weakly_canonical(output) ||
                (std::filesystem::exists(output) && std::filesystem::exists(options.texture) &&
                 std::filesystem::equivalent(options.texture, output)))
                throw std::runtime_error("Texture output must not overwrite its input");
        }
    }
    return options;
}

struct LoadedTexture {
    Pixels pixels;
    std::string name;
    unsigned int format = 0;
};
LoadedTexture LoadTexture(const Options& options) {
    auto result = port::texture::DecodeTxdFile(options.texture, options.textureIndex);
    if (!result.ok) throw std::runtime_error("Decode game texture: " + result.error);
    return {{result.image.width, result.image.height, std::move(result.image.rgba)},
            std::move(result.image.name), result.image.gx_format};
}
void DescribeTexture(Report& report, const LoadedTexture& texture) {
    report.hasTexture = true; report.textureName = texture.name;
    report.textureFormat = texture.format;
    report.textureWidth = texture.pixels.width; report.textureHeight = texture.pixels.height;
}

int TextureSelfTest(const Options& options, Report& report) {
    const LoadedTexture texture = LoadTexture(options);
    Renderer renderer;
    renderer.Initialize(nullptr, texture.pixels.width, texture.pixels.height, true);
    report = renderer.Information(); DescribeTexture(report, texture);
    renderer.SetTexture(texture.pixels);
    const Pixels uploaded = renderer.ReadUploadedTexture();
    if (uploaded.rgba != texture.pixels.rgba)
        throw std::runtime_error("Uploaded texture RGBA differs from decoded source");
    report.checks.push_back("Read back uploaded texture and verified every decoded RGBA byte, including source alpha");
    renderer.DrawTexture();
    const Pixels composite = renderer.Readback();
    report.frames = 1;
    std::size_t nontransparent = 0;
    for (unsigned int y = 0; y < texture.pixels.height; ++y) {
        for (unsigned int x = 0; x < texture.pixels.width; ++x) {
            const std::size_t offset = (static_cast<std::size_t>(y) * texture.pixels.width + x) * 4;
            const unsigned int alpha = texture.pixels.rgba[offset + 3];
            const unsigned int background = ((x / 8 + y / 8) & 1u) ? 192u : 64u;
            bool mismatch = composite.rgba[offset + 3] != 255;
            for (unsigned int channel = 0; channel < 3; ++channel) {
                const unsigned int expected = (texture.pixels.rgba[offset + channel] * alpha +
                    background * (255u - alpha) + 127u) / 255u;
                if (std::abs(static_cast<int>(composite.rgba[offset + channel]) - static_cast<int>(expected)) > 1)
                    mismatch = true;
            }
            ++report.comparedPixels;
            if (mismatch) ++report.mismatchedPixels;
            if (alpha < 255) ++report.transparentPixels;
            if (alpha != 0) ++nontransparent;
        }
    }
    if (report.mismatchedPixels != 0)
        throw std::runtime_error("GPU texture composition differs from expected point-sampled RGBA output");
    if (nontransparent == 0) throw std::runtime_error("Texture self-test requires at least one nontransparent texel");
    report.checks.push_back("Drew a point-sampled texture quad at native dimensions through D3D11 WARP");
    report.checks.push_back("Compared every composite pixel against CPU color/alpha arithmetic within one UNORM step");
    report.checks.push_back("This checks decoded pixels and the Windows display path; console appearance parity is not established");
    WriteBmp(options.capture, composite);
    report.passed = true;
    return 0;
}

int SelfTest(const Options& options, Report& report) {
    Renderer renderer;
    renderer.Initialize(nullptr, 128, 128, true);
    report = renderer.Information();
    report.checks.push_back("Created headless D3D11 WARP device and color/depth targets");
    port::math::Initialize();
    renderer.Draw(0);
    const Pixels first = renderer.Readback();
    renderer.Draw(12000);
    const Pixels second = renderer.Readback();
    report.frames = 2;
    for (std::size_t i = 0; i < second.rgba.size(); i += 4) {
        bool colored = false, changed = false;
        for (std::size_t channel = 0; channel < 3; ++channel) {
            const int expected = static_cast<int>(kBackground[channel]*255.0f+.5f);
            if (std::abs(static_cast<int>(second.rgba[i+channel])-expected) > 2) colored = true;
            if (std::abs(static_cast<int>(second.rgba[i+channel])-static_cast<int>(first.rgba[i+channel])) > 2) changed = true;
        }
        report.coloredPixels += colored ? 1u : 0u;
        report.changedPixels += changed ? 1u : 0u;
    }
    if (report.coloredPixels < 200 || report.changedPixels < 100)
        throw std::runtime_error("GPU readback did not show transformed geometry");
    if (report.coloredPixels > second.width*second.height*3u/4u)
        throw std::runtime_error("Diagnostic geometry unexpectedly covers the image");
    report.checks.push_back("Drew cube vertices transformed by reconstructed matrix.cpp and host math adapters");
    report.checks.push_back("Read back non-background pixels and changed geometry at a second rotation");
    WriteBmp(options.capture, second);
    if (!options.capture.empty()) report.checks.push_back("Saved actual GPU readback as a BMP");
    report.passed = true;
    return 0;
}

struct Application {
    Renderer renderer;
    bool minimized = false;
    std::string failure;
};
LRESULT CALLBACK WindowProcedure(HWND window, UINT message, WPARAM wParam, LPARAM lParam) {
    Application* application = reinterpret_cast<Application*>(GetWindowLongPtrW(window, GWLP_USERDATA));
    if (message == WM_NCCREATE) {
        application = static_cast<Application*>(reinterpret_cast<CREATESTRUCTW*>(lParam)->lpCreateParams);
        SetWindowLongPtrW(window, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(application));
    }
    try {
        switch (message) {
        case WM_SIZE:
            if (application) {
                application->minimized = wParam == SIZE_MINIMIZED;
                const auto width = static_cast<unsigned int>(LOWORD(lParam));
                const auto height = static_cast<unsigned int>(HIWORD(lParam));
                if (!application->minimized && width && height && application->renderer.Ready())
                    application->renderer.Resize(width, height);
            }
            return 0;
        case WM_KEYDOWN:
            if (wParam == VK_ESCAPE) DestroyWindow(window);
            return 0;
        case WM_CLOSE: DestroyWindow(window); return 0;
        case WM_DESTROY: PostQuitMessage(0); return 0;
        case WM_PAINT: ValidateRect(window, nullptr); return 0;
        }
    } catch (const std::exception& error) {
        if (application) application->failure = error.what();
        PostQuitMessage(1);
        return 0;
    }
    return DefWindowProcW(window, message, wParam, lParam);
}

int Interactive(HINSTANCE instance, int show, const Options& options, Report& report) {
    LoadedTexture texture;
    const bool textureMode = !options.texture.empty();
    if (textureMode) texture = LoadTexture(options);
    const wchar_t* className = L"HeroesPCPortBootstrap";
    WNDCLASSEXW windowClass = {};
    windowClass.cbSize = sizeof(windowClass); windowClass.hInstance = instance;
    windowClass.lpfnWndProc = WindowProcedure; windowClass.lpszClassName = className;
    windowClass.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    if (!windowClass.hCursor) throw std::runtime_error("Loading window cursor failed");
    if (!RegisterClassExW(&windowClass) && GetLastError() != ERROR_CLASS_ALREADY_EXISTS)
        throw std::runtime_error("Registering host window failed");
    Application application;
    RECT bounds = {0,0,960,640};
    if (!AdjustWindowRectEx(&bounds, WS_OVERLAPPEDWINDOW, FALSE, 0)) throw std::runtime_error("Sizing host window failed");
    HWND window = CreateWindowExW(0, className, textureMode ?
        L"Heroes PC Port - texture preview" : L"Heroes PC Port - early Windows graphics test",
        WS_OVERLAPPEDWINDOW, CW_USEDEFAULT, CW_USEDEFAULT, bounds.right-bounds.left, bounds.bottom-bounds.top,
        nullptr, nullptr, instance, &application);
    if (!window) throw std::runtime_error("Creating host window failed");
    try {
        RECT client = {};
        if (!GetClientRect(window, &client)) throw std::runtime_error("Reading host window size failed");
        application.renderer.Initialize(window, static_cast<unsigned int>(client.right), static_cast<unsigned int>(client.bottom), options.warp);
        if (textureMode) application.renderer.SetTexture(texture.pixels);
        port::math::Initialize();
        ShowWindow(window, show);
        const auto start = std::chrono::steady_clock::now();
        unsigned int frames = 0;
        MSG message = {};
        bool running = true;
        while (running) {
            while (PeekMessageW(&message, nullptr, 0, 0, PM_REMOVE)) {
                if (message.message == WM_QUIT) { running = false; break; }
                TranslateMessage(&message); DispatchMessageW(&message);
            }
            if (!running) break;
            if (application.minimized) { WaitMessage(); continue; }
            const double seconds = std::chrono::duration<double>(std::chrono::steady_clock::now()-start).count();
            const auto angle = static_cast<std::int32_t>(std::fmod(seconds*9000.0,65536.0));
            if (textureMode) application.renderer.DrawTexture();
            else application.renderer.Draw(angle);
            ++frames;
            // Capture before Present because discard-swap-chain contents after
            // presentation are not guaranteed. Interactive capture is frame1.
            if (frames == 1 && !options.capture.empty()) WriteBmp(options.capture, application.renderer.Readback());
            application.renderer.Present();
            if (options.frameLimit && frames >= options.frameLimit) running = false;
        }
        if (!application.failure.empty()) throw std::runtime_error(application.failure);
        report = application.renderer.Information(); report.frames = frames;
        if (textureMode) DescribeTexture(report, texture);
        report.passed = frames != 0;
        if (!report.passed) throw std::runtime_error("Host closed before any frame was rendered");
        report.checks.push_back(textureMode ?
            "Displayed decoded game texture on a point-sampled quad over a checkerboard; aspect ratio preserved" :
            "Rendered reconstructed matrix transforms through the native Windows D3D11 host");
        if (IsWindow(window)) DestroyWindow(window);
        return 0;
    } catch (...) {
        if (IsWindow(window)) DestroyWindow(window);
        throw;
    }
}
} // namespace

int WINAPI wWinMain(HINSTANCE instance, HINSTANCE, PWSTR, int show) {
    Options options;
    Report report;
    const std::wstring commandLine = GetCommandLineW();
    const bool headlessRequested = commandLine.find(L"--self-test") != std::wstring::npos ||
        commandLine.find(L"--texture-self-test") != std::wstring::npos;
    try {
        options = ParseOptions();
        const int code = options.selfTest ? SelfTest(options, report) :
            options.textureSelfTest ? TextureSelfTest(options, report) : Interactive(instance, show, options, report);
        WriteReport(options.report, report);
        return code;
    } catch (const std::exception& error) {
        report.passed = false; report.error = error.what();
        try { WriteReport(options.report, report); } catch (...) {}
        OutputDebugStringA((std::string("Heroes PC port bootstrap: ")+error.what()+"\n").c_str());
        if (!headlessRequested) MessageBoxA(nullptr, error.what(), "PC port graphics test", MB_OK | MB_ICONERROR);
        return 1;
    }
}
