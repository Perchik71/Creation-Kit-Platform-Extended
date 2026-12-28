// Copyright © 2025 aka CKPE team. All rights reserved.
// Contacts: <email:timencevaleksej@gmail.com>
// License: https://www.gnu.org/licenses/lgpl-3.0.html

#include "..\CKPE.Common\resource.h"
#include <CKPE.Common.Interface.h>
#include <CKPE.Fallout4.D3D11ImagespaceAA.h>

namespace CKPE
{
	namespace Fallout4
	{
		D3D11ImagespaceAA::D3D11ImagespaceAA() :
			_Init(false), _hWindow(nullptr), _Enabled(true)
		{
			_PShaderEffectFXAA	= std::make_unique<D3D11PixelShader>(D3D11ShaderEngine::Singleton.GetSingleton(), "PS_FXAA_D3D11ImagespaceAA");
			_PostFrame			= std::make_unique<D3D11ShaderTexture>(D3D11ShaderEngine::Singleton.GetSingleton(), "PostFrame_D3D11ImagespaceAA");
			_VShader			= std::make_unique<D3D11VertexShader>(D3D11ShaderEngine::Singleton.GetSingleton(), "VS_D3D11ImagespaceAA");
			_BackRes			= std::make_unique<D3D11ShaderResourceView>(D3D11ShaderEngine::Singleton.GetSingleton(), "BackRes_D3D11ImagespaceAA");
			_BackSmp			= std::make_unique<D3D11SamplerState>(D3D11ShaderEngine::Singleton.GetSingleton(), "BackSmp_D3D11ImagespaceAA");
			_State				= std::make_unique<D3D11State>(D3D11ShaderEngine::Singleton.GetSingleton(), "State_D3D11ImagespaceAA");
			_Frame				= std::make_unique<D3D11ShaderTexture>(D3D11ShaderEngine::Singleton.GetSingleton(), "Frame_D3D11ImagespaceAA");
			_RTVFrame			= std::make_unique<D3D11RenderTargetView>(D3D11ShaderEngine::Singleton.GetSingleton(), "RTVFrame_D3D11ImagespaceAA");
			_DataBuffer			= std::make_unique<D3D11ShaderBuffer>(D3D11ShaderEngine::Singleton.GetSingleton(), "DataBuffer_D3D11ImagespaceAA");
		}

		bool D3D11ImagespaceAA::Install(HWND hWindow)
		{
			if (_Init)
				return true;

			CD3D11_SAMPLER_DESC DescSmp(D3D11_DEFAULT);
			auto inst = (HMODULE)Common::Interface::GetSingleton()->GetInstanceDLL();

			_Init =
				_PShaderEffectFXAA->LoadFromResource((HMODULE)inst, IDS_FXAA_PS) &&
				_VShader->LoadFromResource((HMODULE)inst, IDS_FXAA_VS) &&
				_VShader->InitData(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLESTRIP, {
					{ -1.0f, 1.0f }, { 0.0f, 0.0f },	// point at top-left
					{ 1.0f, 1.0f }, { 1.0f, 0.0f },		// point at top-right
					{ -1.0f, -1.0f }, { 0.0f, 1.0f },	// point at bottom-left
					{ 1.0f, -1.0f }, { 1.0f, 1.0f },	// point at bottom-right
					}) && 
					_PShaderEffectFXAA->Install() && _VShader->Install() && _BackSmp->Create(std::addressof(DescSmp));
			
			_hWindow = hWindow;

			return _Init;
		}

		void D3D11ImagespaceAA::Draw(IDXGISwapChain* SwapChain) const
		{
			if (!_Init || !_Enabled) return;

			ComPtr<ID3D11Texture2D> Back;
			SwapChain->GetBuffer(0, __uuidof(ID3D11Texture2D), (void**)Back.GetAddressOf());
			if (Back)
			{
				if (!_Frame->Create(Back.Get(), D3D11_BIND_SHADER_RESOURCE | D3D11_BIND_RENDER_TARGET))
					return;

				auto FrameDesc = _Frame->GetDesc();

				CD3D11_SHADER_RESOURCE_VIEW_DESC ResFrameDesc(D3D11_SRV_DIMENSION::D3D11_SRV_DIMENSION_TEXTURE2D, FrameDesc->Format);
				CD3D11_RENDER_TARGET_VIEW_DESC   RTVDesc(D3D11_RTV_DIMENSION::D3D11_RTV_DIMENSION_TEXTURE2D, FrameDesc->Format);

				auto This = const_cast<D3D11ImagespaceAA*>(this);
				This->_Data.tilesize.x = 1.f / FrameDesc->Width;
				This->_Data.tilesize.y = 1.f / FrameDesc->Height;

				if (!_DataBuffer->Create(reinterpret_cast<const void*>(std::addressof(This->_Data)), sizeof(D3D11ImagespaceAA::Data),
					D3D11_BIND_CONSTANT_BUFFER, D3D11_USAGE_DYNAMIC, D3D11_CPU_ACCESS_WRITE))
					return;

				_State->PushState();

				try
				{
					auto Eng = D3D11ShaderEngine::Singleton.GetSingleton();

					// Явно привязываем BackBuffer текущего SwapChain как цель рендеринга
					if (!_RTVFrame->Create(Back.Get(), std::addressof(RTVDesc)))
					{
						_State->PopState();
						return;
					}
					ID3D11RenderTargetView* rtv = _RTVFrame->Get();
					Eng->DeviceContext()->OMSetRenderTargets(1, &rtv, nullptr);

					// Setup viewport строго по размерам BackBuffer'а текущего окна
					D3D11_VIEWPORT vp{};
					vp.Width	= static_cast<float>(FrameDesc->Width);
					vp.Height	= static_cast<float>(FrameDesc->Height);
					vp.MaxDepth = 1.0f;

					Eng->DeviceContext()->RSSetViewports(1, std::addressof(vp));

					// Setup shader and vertex buffers
					Eng->DeviceContext()->GSSetShader(nullptr, nullptr, 0);
					Eng->DeviceContext()->HSSetShader(nullptr, nullptr, 0);
					Eng->DeviceContext()->DSSetShader(nullptr, nullptr, 0);
					Eng->DeviceContext()->CSSetShader(nullptr, nullptr, 0);

					// Setup blend state
					const float blend_factor[4] = { 0.f, 0.f, 0.f, 0.f };
					Eng->DeviceContext()->OMSetBlendState(nullptr, blend_factor, 0xffffffff);
					Eng->DeviceContext()->OMSetDepthStencilState(nullptr, 0);
					Eng->DeviceContext()->RSSetState(nullptr);
					Eng->DeviceContext()->RSSetScissorRects(0, nullptr);

					_BackRes->Create(_Frame->Get(), std::addressof(ResFrameDesc));
					_BackRes->Bind(CKPE_PIXEL_SHADER, 0);
					_BackSmp->Bind(CKPE_PIXEL_SHADER, 0);
					_DataBuffer->Bind(CKPE_PIXEL_SHADER, 0);
					_VShader->Bind();
					_PShaderEffectFXAA->Bind();
					Eng->DeviceContext()->Draw(4, 0);
					_DataBuffer->Unbind();
				}
				catch (const std::exception& e)
				{
					_ERROR("[ERROR] D3D11ImagespaceAA: %s", e.what());
				}

				_State->PopState();
			}
		}
	}
}