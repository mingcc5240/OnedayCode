#pragma once
#include "Memory.h"
#include "TextureDecoder.h"
#include <d3d11.h>
#include <d3dcompiler.h>
#include <wrl/client.h>
#include <vector>
#include <cstdint>
#include <cstring>

using Microsoft::WRL::ComPtr;

class Renderer {
public:
    static constexpr int WIDTH = 640;
    static constexpr int HEIGHT = 480;

    bool Initialize(HWND hwnd) {
        DXGI_SWAP_CHAIN_DESC scd = {};
        scd.BufferCount = 1;
        scd.BufferDesc.Width = WIDTH;
        scd.BufferDesc.Height = HEIGHT;
        scd.BufferDesc.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
        scd.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT;
        scd.OutputWindow = hwnd;
        scd.SampleDesc.Count = 1;
        scd.Windowed = TRUE;

        HRESULT hr = D3D11CreateDeviceAndSwapChain(
            nullptr, D3D_DRIVER_TYPE_HARDWARE, nullptr, 0, nullptr, 0,
            D3D11_SDK_VERSION, &scd, &swapChain, &device, nullptr, &context
        );
        if (FAILED(hr)) return false;

        ComPtr<ID3D11Texture2D> backBuffer;
        swapChain->GetBuffer(0, IID_PPV_ARGS(&backBuffer));
        device->CreateRenderTargetView(backBuffer.Get(), nullptr, &renderTargetView);

        // 3D 깊이 버퍼 (PowerVR2 1/W 깊이 처리용 D32_FLOAT)
        D3D11_TEXTURE2D_DESC depthDesc = {};
        depthDesc.Width = WIDTH;
        depthDesc.Height = HEIGHT;
        depthDesc.MipLevels = 1;
        depthDesc.ArraySize = 1;
        depthDesc.Format = DXGI_FORMAT_D32_FLOAT;
        depthDesc.SampleDesc.Count = 1;
        depthDesc.Usage = D3D11_USAGE_DEFAULT;
        depthDesc.BindFlags = D3D11_BIND_DEPTH_STENCIL;

        ComPtr<ID3D11Texture2D> depthTex;
        if (FAILED(device->CreateTexture2D(&depthDesc, nullptr, &depthTex))) return false;
        if (FAILED(device->CreateDepthStencilView(depthTex.Get(), nullptr, &depthStencilView))) return false;

        D3D11_DEPTH_STENCIL_DESC dsDesc = {};
        dsDesc.DepthEnable = TRUE;
        dsDesc.DepthWriteMask = D3D11_DEPTH_WRITE_MASK_ALL;
        dsDesc.DepthFunc = D3D11_COMPARISON_GREATER_EQUAL; // PowerVR2 1/W: 클수록 카메라에 가까움
        if (FAILED(device->CreateDepthStencilState(&dsDesc, &depthStencilState))) return false;

        dsDesc.DepthWriteMask = D3D11_DEPTH_WRITE_MASK_ZERO; // 반투명 폴리곤은 깊이 버퍼에 쓰지 않음
        if (FAILED(device->CreateDepthStencilState(&dsDesc, &depthStencilNoWriteState))) return false;

        D3D11_VIEWPORT vp = { 0.0f, 0.0f, static_cast<float>(WIDTH), static_cast<float>(HEIGHT), 0.0f, 1.0f };
        context->RSSetViewports(1, &vp);

        D3D11_TEXTURE2D_DESC texDesc = {};
        texDesc.Width = WIDTH;
        texDesc.Height = HEIGHT;
        texDesc.MipLevels = 1;
        texDesc.ArraySize = 1;
        texDesc.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
        texDesc.SampleDesc.Count = 1;
        texDesc.Usage = D3D11_USAGE_DYNAMIC;
        texDesc.BindFlags = D3D11_BIND_SHADER_RESOURCE;
        texDesc.CPUAccessFlags = D3D11_CPU_ACCESS_WRITE;

        device->CreateTexture2D(&texDesc, nullptr, &framebufferTex);
        device->CreateShaderResourceView(framebufferTex.Get(), nullptr, &framebufferSRV);

        framebuffer.resize(WIDTH * HEIGHT, 0xFF101820);

        return CreateShadersAndSampler() && Init3DPipeline();
    }

    void RenderFrame(const Memory& mem) {
       
        // 1. PowerVR2 ISP_BACKGND_T 배경 컬러 추출 (0으로 읽히는 프레임은 이전 유효 배경색 유지)
        static float clearColor[4] = { 0.78f, 0.88f, 0.90f, 1.0f };
        if (mem.hw.isp_backgnd_t != 0) {
            uint32_t tagAddr = ((mem.hw.isp_backgnd_t >> 3) & 0x1FFFFF) * 4;
            uint32_t colorAddr = (tagAddr + (3 + 3) * 4) & (Memory::VRAM_SIZE - 4);
            uint32_t bgCol = *reinterpret_cast<const uint32_t*>(&mem.vram[colorAddr]);

            if ((bgCol & 0x00FFFFFF) != 0) { // 유효한 배경색일 때만 갱신
                clearColor[0] = ((bgCol >> 16) & 0xFF) / 255.0f;
                clearColor[1] = ((bgCol >> 8) & 0xFF) / 255.0f;
                clearColor[2] = (bgCol & 0xFF) / 255.0f;
                clearColor[3] = 1.0f;
            }
        }
        // 2. 완성된 TA 프레임 스냅샷(renderBatches)이 있으면 3D 렌더링, 없으면 2D VRAM 출력
        if (!mem.ta.renderBatches.empty()) {
            context->OMSetRenderTargets(1, renderTargetView.GetAddressOf(), depthStencilView.Get());
            context->ClearRenderTargetView(renderTargetView.Get(), clearColor);
            context->ClearDepthStencilView(depthStencilView.Get(), D3D11_CLEAR_DEPTH, 0.0f, 0);

            RenderTAPolygons(mem);
        }
        else {
            // 2D 풀스크린 쿼드 출력 시에는 Depth 테스트 비활성화(DSV = nullptr)
            context->OMSetRenderTargets(1, renderTargetView.GetAddressOf(), nullptr);
            context->ClearRenderTargetView(renderTargetView.Get(), clearColor);

            UpdateFramebufferFromVRAM(mem);
            D3D11_MAPPED_SUBRESOURCE mapped;
            if (SUCCEEDED(context->Map(framebufferTex.Get(), 0, D3D11_MAP_WRITE_DISCARD, 0, &mapped))) {
                uint8_t* dst = static_cast<uint8_t*>(mapped.pData);
                const uint8_t* src = reinterpret_cast<const uint8_t*>(framebuffer.data());
                for (int y = 0; y < HEIGHT; ++y) {
                    std::memcpy(dst + y * mapped.RowPitch, src + y * WIDTH * 4, WIDTH * 4);
                }
                context->Unmap(framebufferTex.Get(), 0);
            }

            context->RSSetState(nullptr);
            context->OMSetDepthStencilState(nullptr, 0);
            context->OMSetBlendState(nullptr, nullptr, 0xFFFFFFFF);
            context->IASetInputLayout(nullptr);
            context->VSSetShader(vertexShader.Get(), nullptr, 0);
            context->PSSetShader(pixelShader.Get(), nullptr, 0);
            context->PSSetShaderResources(0, 1, framebufferSRV.GetAddressOf());
            context->PSSetSamplers(0, 1, samplerState.GetAddressOf());
            context->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLESTRIP);
            context->Draw(4, 0);
        }

        swapChain->Present(1, 0);
    }

private:
    ComPtr<ID3D11Device> device;
    ComPtr<ID3D11DeviceContext> context;
    ComPtr<IDXGISwapChain> swapChain;
    ComPtr<ID3D11RenderTargetView> renderTargetView;
    ComPtr<ID3D11DepthStencilView> depthStencilView;
    ComPtr<ID3D11DepthStencilState> depthStencilState;
    ComPtr<ID3D11RasterizerState> rasterizerState;

    ComPtr<ID3D11Texture2D> framebufferTex;
    ComPtr<ID3D11ShaderResourceView> framebufferSRV;
    ComPtr<ID3D11VertexShader> vertexShader;
    ComPtr<ID3D11PixelShader> pixelShader;
    ComPtr<ID3D11SamplerState> samplerState;

    ComPtr<ID3D11VertexShader> vs3D;
    ComPtr<ID3D11PixelShader> ps3D;
    ComPtr<ID3D11InputLayout> inputLayout3D;
    ComPtr<ID3D11BlendState> alphaBlendState;
    ComPtr<ID3D11ShaderResourceView> whiteTexSRV;

    ComPtr<ID3D11DepthStencilState> depthStencilNoWriteState;

    std::vector<uint32_t> framebuffer;

    void UpdateFramebufferFromVRAM(const Memory& mem) {
        uint32_t offset = mem.hw.fb_r_sof1;
        uint32_t depthMode = (mem.hw.fb_r_ctrl >> 2) & 0x3;

        for (int i = 0; i < WIDTH * HEIGHT; ++i) {
            if (depthMode == 1 || depthMode == 0) {
                uint32_t addr = (offset + i * 2) & (Memory::VRAM_SIZE - 2);
                uint16_t pixel16 = *reinterpret_cast<const uint16_t*>(&mem.vram[addr]);

                uint8_t r, g, b;
                if (depthMode == 1) {
                    r = ((pixel16 >> 11) & 0x1F) * 255 / 31;
                    g = ((pixel16 >> 5) & 0x3F) * 255 / 63;
                    b = (pixel16 & 0x1F) * 255 / 31;
                }
                else {
                    r = ((pixel16 >> 10) & 0x1F) * 255 / 31;
                    g = ((pixel16 >> 5) & 0x1F) * 255 / 31;
                    b = (pixel16 & 0x1F) * 255 / 31;
                }
                framebuffer[i] = 0xFF000000 | (b << 16) | (g << 8) | r;
            }
            else {
                uint32_t addr = (offset + i * 4) & (Memory::VRAM_SIZE - 4);
                uint32_t pixel32 = *reinterpret_cast<const uint32_t*>(&mem.vram[addr]);
                uint8_t r = (pixel32 >> 16) & 0xFF;
                uint8_t g = (pixel32 >> 8) & 0xFF;
                uint8_t b = pixel32 & 0xFF;
                framebuffer[i] = 0xFF000000 | (b << 16) | (g << 8) | r;
            }
        }
    }

    bool CreateShadersAndSampler() {
        const char* hlsl = R"(
            struct VS_OUT {
                float4 pos : SV_POSITION;
                float2 uv  : TEXCOORD0;
            };
            VS_OUT VS(uint id : SV_VertexID) {
                VS_OUT o;
                o.uv = float2((id << 1) & 2, id & 2);
                o.pos = float4(o.uv * float2(2.0f, -2.0f) + float2(-1.0f, 1.0f), 0.0f, 1.0f);
                return o;
            }
            Texture2D tex : register(t0);
            SamplerState smp : register(s0);
            float4 PS(VS_OUT i) : SV_TARGET {
                return tex.Sample(smp, i.uv);
            }
        )";

        ComPtr<ID3DBlob> vsBlob, psBlob;
        if (FAILED(D3DCompile(hlsl, std::strlen(hlsl), nullptr, nullptr, nullptr, "VS", "vs_5_0", 0, 0, &vsBlob, nullptr))) return false;
        if (FAILED(D3DCompile(hlsl, std::strlen(hlsl), nullptr, nullptr, nullptr, "PS", "ps_5_0", 0, 0, &psBlob, nullptr))) return false;

        device->CreateVertexShader(vsBlob->GetBufferPointer(), vsBlob->GetBufferSize(), nullptr, &vertexShader);
        device->CreatePixelShader(psBlob->GetBufferPointer(), psBlob->GetBufferSize(), nullptr, &pixelShader);

        D3D11_SAMPLER_DESC sampDesc = {};
        sampDesc.Filter = D3D11_FILTER_MIN_MAG_MIP_LINEAR;
        sampDesc.AddressU = D3D11_TEXTURE_ADDRESS_CLAMP;
        sampDesc.AddressV = D3D11_TEXTURE_ADDRESS_CLAMP;
        sampDesc.AddressW = D3D11_TEXTURE_ADDRESS_CLAMP;
        device->CreateSamplerState(&sampDesc, &samplerState);

        return true;
    }

    bool Init3DPipeline() {
        const char* hlsl3D = R"(
            struct VS_IN {
                float3 pos : POSITION;
                float2 uv  : TEXCOORD0;
                float4 col : COLOR;
            };
            struct VS_OUT {
                float4 pos : SV_POSITION;
                float2 uv  : TEXCOORD0;
                float4 col : COLOR;
            };
            VS_OUT VS3D(VS_IN i) {
                VS_OUT o;
                float ndcX = (i.pos.x / 320.0f) - 1.0f;
                float ndcY = 1.0f - (i.pos.y / 240.0f);
                float zVal = saturate(1.0f - (1.0f / (1.0f + max(i.pos.z, 0.0f))));
                o.pos = float4(ndcX, ndcY, zVal, 1.0f);
                o.uv  = i.uv;
                o.col = i.col;
                return o;
            }
            Texture2D tex : register(t0);
            SamplerState smp : register(s0);
            float4 PS3D(VS_OUT i) : SV_TARGET {
                return tex.Sample(smp, i.uv) * i.col;
            }
        )";

        ComPtr<ID3DBlob> vsBlob, psBlob;
        if (FAILED(D3DCompile(hlsl3D, std::strlen(hlsl3D), nullptr, nullptr, nullptr, "VS3D", "vs_5_0", 0, 0, &vsBlob, nullptr))) return false;
        if (FAILED(D3DCompile(hlsl3D, std::strlen(hlsl3D), nullptr, nullptr, nullptr, "PS3D", "ps_5_0", 0, 0, &psBlob, nullptr))) return false;

        device->CreateVertexShader(vsBlob->GetBufferPointer(), vsBlob->GetBufferSize(), nullptr, &vs3D);
        device->CreatePixelShader(psBlob->GetBufferPointer(), psBlob->GetBufferSize(), nullptr, &ps3D);

        D3D11_INPUT_ELEMENT_DESC layout[] = {
            { "POSITION", 0, DXGI_FORMAT_R32G32B32_FLOAT,    0, 0,  D3D11_INPUT_PER_VERTEX_DATA, 0 },
            { "TEXCOORD", 0, DXGI_FORMAT_R32G32_FLOAT,       0, 12, D3D11_INPUT_PER_VERTEX_DATA, 0 },
            { "COLOR",    0, DXGI_FORMAT_R32G32B32A32_FLOAT, 0, 20, D3D11_INPUT_PER_VERTEX_DATA, 0 },
        };
        device->CreateInputLayout(layout, 3, vsBlob->GetBufferPointer(), vsBlob->GetBufferSize(), &inputLayout3D);

        D3D11_RASTERIZER_DESC rsDesc = {};
        rsDesc.FillMode = D3D11_FILL_SOLID;
        rsDesc.CullMode = D3D11_CULL_NONE; // 양면 렌더링 (트라이앵글 스트립 구멍 뚫림 방지)
        rsDesc.DepthClipEnable = TRUE;
        device->CreateRasterizerState(&rsDesc, &rasterizerState);

        D3D11_BLEND_DESC blendDesc = {};
        blendDesc.RenderTarget[0].BlendEnable = TRUE;
        blendDesc.RenderTarget[0].SrcBlend = D3D11_BLEND_SRC_ALPHA;
        blendDesc.RenderTarget[0].DestBlend = D3D11_BLEND_INV_SRC_ALPHA;
        blendDesc.RenderTarget[0].BlendOp = D3D11_BLEND_OP_ADD;
        blendDesc.RenderTarget[0].SrcBlendAlpha = D3D11_BLEND_ONE;
        blendDesc.RenderTarget[0].DestBlendAlpha = D3D11_BLEND_ZERO;
        blendDesc.RenderTarget[0].BlendOpAlpha = D3D11_BLEND_OP_ADD;
        blendDesc.RenderTarget[0].RenderTargetWriteMask = D3D11_COLOR_WRITE_ENABLE_ALL;
        device->CreateBlendState(&blendDesc, &alphaBlendState);

        uint32_t whitePixel = 0xFFFFFFFF;
        D3D11_TEXTURE2D_DESC td = { 1, 1, 1, 1, DXGI_FORMAT_R8G8B8A8_UNORM,{ 1, 0 }, D3D11_USAGE_IMMUTABLE, D3D11_BIND_SHADER_RESOURCE, 0, 0 };
        D3D11_SUBRESOURCE_DATA sd = { &whitePixel, 4, 0 };
        ComPtr<ID3D11Texture2D> wTex;
        device->CreateTexture2D(&td, &sd, &wTex);
        device->CreateShaderResourceView(wTex.Get(), nullptr, &whiteTexSRV);

        return true;
    }

    ComPtr<ID3D11ShaderResourceView> CreateBatchTextureSRV(const Memory& mem, const TextureInfo& info) {
        if (!info.enabled) return whiteTexSRV;

        uint32_t globalStride = (mem.hw.text_control & 0x1F) * 32;
        uint32_t strideW = (info.strideWidth > 0 && globalStride > 0) ? globalStride : info.strideWidth;

        auto pixels = TextureDecoder::DecodeTexture(
            mem.vram, info.vramOffset, info.width, info.height,
            strideW, info.format, info.twiddled, info.isVQ
        );

        D3D11_TEXTURE2D_DESC td = {};
        td.Width = info.width;
        td.Height = info.height;
        td.MipLevels = 1;
        td.ArraySize = 1;
        td.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
        td.SampleDesc.Count = 1;
        td.Usage = D3D11_USAGE_IMMUTABLE;
        td.BindFlags = D3D11_BIND_SHADER_RESOURCE;

        D3D11_SUBRESOURCE_DATA sd = { pixels.data(), info.width * 4, 0 };
        ComPtr<ID3D11Texture2D> tex;
        if (FAILED(device->CreateTexture2D(&td, &sd, &tex))) return whiteTexSRV;

        ComPtr<ID3D11ShaderResourceView> srv;
        device->CreateShaderResourceView(tex.Get(), nullptr, &srv);
        return srv;
    }

    void RenderTAPolygons(const Memory& mem) {
        float blendFactor[4] = { 0, 0, 0, 0 };
        context->RSSetState(rasterizerState.Get());
        context->OMSetDepthStencilState(depthStencilState.Get(), 0);
        context->OMSetBlendState(alphaBlendState.Get(), blendFactor, 0xFFFFFFFF);
        context->IASetInputLayout(inputLayout3D.Get());
        context->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
        context->VSSetShader(vs3D.Get(), nullptr, 0);
        context->PSSetShader(ps3D.Get(), nullptr, 0);
        context->PSSetSamplers(0, 1, samplerState.GetAddressOf());

        /*
        for (const auto& batch : mem.ta.renderBatches) {
            if (batch.vertices.empty()) continue;

            D3D11_BUFFER_DESC bd = {};
            bd.Usage = D3D11_USAGE_IMMUTABLE;
            bd.ByteWidth = static_cast<UINT>(sizeof(TAVertex) * batch.vertices.size());
            bd.BindFlags = D3D11_BIND_VERTEX_BUFFER;

            D3D11_SUBRESOURCE_DATA initData = { batch.vertices.data(), 0, 0 };
            ComPtr<ID3D11Buffer> vb;
            if (FAILED(device->CreateBuffer(&bd, &initData, &vb))) continue;

            ComPtr<ID3D11ShaderResourceView> srv = CreateBatchTextureSRV(mem, batch.tex);
            context->PSSetShaderResources(0, 1, srv.GetAddressOf());

            UINT stride = sizeof(TAVertex);
            UINT offset = 0;
            context->IASetVertexBuffers(0, 1, vb.GetAddressOf(), &stride, &offset);
            context->Draw(static_cast<UINT>(batch.vertices.size()), 0);
        } */
        //
        const uint8_t passOrder[3] = { 0, 4, 2 }; // Opaque -> Punch-Through -> Translucent
        for (uint8_t pass : passOrder) {
            if (pass == 0) {
                // 불투명: DepthWrite ON, Alpha Blend OFF
                context->OMSetDepthStencilState(depthStencilState.Get(), 0);
                context->OMSetBlendState(nullptr, nullptr, 0xFFFFFFFF);
            }
            else if (pass == 4) {
                // Punch-Through: DepthWrite ON, Alpha Blend ON
                context->OMSetDepthStencilState(depthStencilState.Get(), 0);
                context->OMSetBlendState(alphaBlendState.Get(), blendFactor, 0xFFFFFFFF);
            }
            else {
                // 반투명: DepthWrite OFF, Alpha Blend ON
                context->OMSetDepthStencilState(depthStencilNoWriteState.Get(), 0);
                context->OMSetBlendState(alphaBlendState.Get(), blendFactor, 0xFFFFFFFF);
            }

            for (const auto& batch : mem.ta.renderBatches) {
                if (batch.listType != pass || batch.vertices.empty()) continue;

                D3D11_BUFFER_DESC bd = {};
                bd.Usage = D3D11_USAGE_IMMUTABLE;
                bd.ByteWidth = static_cast<UINT>(sizeof(TAVertex) * batch.vertices.size());
                bd.BindFlags = D3D11_BIND_VERTEX_BUFFER;

                D3D11_SUBRESOURCE_DATA initData = { batch.vertices.data(), 0, 0 };
                ComPtr<ID3D11Buffer> vb;
                if (FAILED(device->CreateBuffer(&bd, &initData, &vb))) continue;

                ComPtr<ID3D11ShaderResourceView> srv = CreateBatchTextureSRV(mem, batch.tex);
                context->PSSetShaderResources(0, 1, srv.GetAddressOf());

                UINT stride = sizeof(TAVertex);
                UINT offset = 0;
                context->IASetVertexBuffers(0, 1, vb.GetAddressOf(), &stride, &offset);
                context->Draw(static_cast<UINT>(batch.vertices.size()), 0);
            }
        }

        //
    }
};