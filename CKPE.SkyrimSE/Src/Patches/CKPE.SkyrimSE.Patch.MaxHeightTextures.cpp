// Copyright © 2027 aka CKPE team. All rights reserved.
// Contacts: <email:timencevaleksej@gmail.com>
// License: https://www.gnu.org/licenses/lgpl-3.0.html

#include <windows.h>
#include <d3d11_2.h>
#include <algorithm>
#include <atomic>
#include <mutex>
#include <unordered_set>
#include <vector>
#include <CKPE.Utils.h>
#include <CKPE.Application.h>
#include <CKPE.Common.Interface.h>
#include <CKPE.Common.LogWindow.h>
#include <CKPE.SkyrimSE.VersionLists.h>
#include <EditorAPI/N/NiSourceTexture.h>
#include <Patches/CKPE.SkyrimSE.Patch.MaxHeightTextures.h>
#include <Patches/CKPE.SkyrimSE.Patch.RenderWindow.h>

namespace CKPE
{
	namespace SkyrimSE
	{
		namespace Patch
		{
			using TGenerate = void(void*);
			using TUnloadAll = void(void*);
			using TCreateTexture = std::int32_t(void*, const std::uint32_t*, const void*, std::size_t, void**,
				std::size_t, std::int32_t);

			// Width and height in pixels
			constexpr static std::size_t MAX_HEIGHT_TEXTURE_SIZE = 64;

			static TGenerate* pointer_MaxHeightTextures_Generate = nullptr;
			static TUnloadAll* pointer_MaxHeightTextures_UnloadAll = nullptr;
			static TCreateTexture* pointer_MaxHeightTextures_CreateTexture = nullptr;

			static std::atomic<bool> MaxHeightTexturesActive = false;
			// The reduced textures of the renderer (BSGraphics::Texture), released ones aren't removed
			static std::unordered_set<const void*> MaxHeightTexturesReduced;
			static std::mutex MaxHeightTexturesLock;
			static std::uint32_t MaxHeightTexturesCount = 0;
			static std::uint64_t MaxHeightTexturesBytes = 0;

			MaxHeightTextures::MaxHeightTextures() : Common::Patch()
			{
				SetName("Max Height Textures");
			}

			bool MaxHeightTextures::HasOption() const noexcept(true)
			{
				return false;
			}

			const char* MaxHeightTextures::GetOptionName() const noexcept(true)
			{
				return nullptr;
			}

			bool MaxHeightTextures::HasDependencies() const noexcept(true)
			{
				return false;
			}

			std::vector<std::string> MaxHeightTextures::GetDependencies() const noexcept(true)
			{
				return {};
			}

			bool MaxHeightTextures::SupportsAddressLibrary() const noexcept(true)
			{
				return true;
			}

			bool MaxHeightTextures::DoQuery() const noexcept(true)
			{
				// The editor code has been checked with this version only
				return VersionLists::GetEditorVersion() == VersionLists::EDITOR_SKYRIM_SE_1_7_99_0;
			}

			bool MaxHeightTextures::DoActive([[maybe_unused]] Common::RelocatorDB::PatchDB* db) noexcept(true)
			{
				using namespace Common;

				//
				// The max height data of a worldspace is measured with rays against the collision and the land.
				// Nothing is drawn, but the editor loads the textures of all objects in full size for it, and many
				// of them stay in memory until a whole column of cells is done.
				//
				// The function that creates a texture from a .dds file can already skip the mipmaps above a given
				// size, the editor always passes 0 (no limit). So a limit is passed during the generation. What is
				// still in use after it, such as the sky, is loaded again in full size.
				//
				// Direct3D can keep released textures and meshes until the next frame, and there is none during the
				// generation. So make it destroy them after each column of cells, when the editor unloads everything.
				//
				const Relocation create(ID(211408), 0x195);
				if (create.BranchTargetTo(ID(355109)))
				{
					pointer_MaxHeightTextures_CreateTexture = reinterpret_cast<TCreateTexture*>(
						create.WriteCall(&CreateTexture));
					pointer_MaxHeightTextures_Generate = reinterpret_cast<TGenerate*>(
						Relocation(ID(236902)).WriteJump(&Generate));
				}

				const Relocation unload(ID(236902), 0x5C0);
				if (unload.BranchTargetTo(ID(199017)))
					pointer_MaxHeightTextures_UnloadAll = reinterpret_cast<TUnloadAll*>(unload.WriteCall(&UnloadAll));

				return true;
			}

			bool MaxHeightTextures::IsGenerating() noexcept(true)
			{
				return MaxHeightTexturesActive;
			}

			// Generates the max height data of one worldspace
			void MaxHeightTextures::Generate(void* World)
			{
				MaxHeightTexturesActive = true;
				pointer_MaxHeightTextures_Generate(World);
				CloseWorldspace();
				MaxHeightTexturesActive = false;

				RestoreTextures();
			}

			// Closes the worldspace that the generation leaves open
			void MaxHeightTextures::CloseWorldspace()
			{
				// The generation opens the worldspace again after each time it has unloaded everything, also after
				// the last column of cells. The render window then draws a worldspace without any cell, and that can
				// flash rapidly. So leave it like after the start of the editor, when nothing has been loaded yet.
				fast_call<void>(Common::ID(199017).Address(), *reinterpret_cast<void**>(Common::ID(43514).Address()));

				// The render window has to forget its cell too, otherwise the same one may not be loaded again
				fast_call<void>(Common::ID(372430).Address(), *reinterpret_cast<void**>(Common::ID(78593).Address()));
				RenderWindow::setFlagUnloadCell();

				_CONSOLE("Max height data: the worldspace has been closed, nothing is loaded in the render window");
			}

			// Unloads all cells and everything that isn't used anymore
			void MaxHeightTextures::UnloadAll(void* TES)
			{
				pointer_MaxHeightTextures_UnloadAll(TES);

				// The renderer has a lock for the device context
				const auto renderer = Common::ID(549085).Address();
				fast_call<void>(Common::ID(654445).Address(), renderer);
				(*reinterpret_cast<ID3D11DeviceContext**>(Common::ID(556751).Address()))->Flush();
				fast_call<void>(Common::ID(105465).Address(), renderer);
			}

			static bool CanBeReduced(const std::uint32_t* Header) noexcept(true)
			{
				// DDS_HEADER: 2 - height, 3 - width, 6 - number of mipmaps, 20 - format, 27 - caps2
				if ((Header[6] <= 1) || (std::max(Header[2], Header[3]) <= MAX_HEIGHT_TEXTURE_SIZE))
					return false;

				// The editor counts the skipped mipmaps for each face, so a cubemap or an array would get a wrong
				// number of them, CTD
				if (Header[27] & 0x200)
					return false;

				// DDS_HEADER_DXT10: 33 - flags (4 - cubemap), 34 - size of the array
				return (Header[20] != 0x30315844) || (!(Header[33] & 0x4) && (Header[34] <= 1));
			}

			// CreateTextureFromDDS of DDSTextureLoader (DirectXTex), it's also called by the threads that load objects
			std::int32_t MaxHeightTextures::CreateTexture(void* Device, const std::uint32_t* Header, const void* Data,
				std::size_t Size, void** Texture, std::size_t MaxSize, std::int32_t ForceSRGB)
			{
				if (MaxHeightTexturesActive && CanBeReduced(Header))
				{
					auto hr = pointer_MaxHeightTextures_CreateTexture(Device, Header, Data, Size, Texture,
						MAX_HEIGHT_TEXTURE_SIZE, ForceSRGB);
					if (SUCCEEDED(hr))
					{
						const std::lock_guard lock(MaxHeightTexturesLock);
						MaxHeightTexturesReduced.insert(*Texture);
						MaxHeightTexturesCount++;
						MaxHeightTexturesBytes += Size;
						return hr;
					}

					// There is no mipmap of that size, or the renderer doesn't accept it
				}

				return pointer_MaxHeightTextures_CreateTexture(Device, Header, Data, Size, Texture, MaxSize, ForceSRGB);
			}

			// The editor counts the references of a Ni object in 32 bits
			static volatile long* GetReferences(EditorAPI::NiAPI::NiTexture* Texture) noexcept(true)
			{
				return reinterpret_cast<volatile long*>(reinterpret_cast<std::uintptr_t>(Texture) + 0x8);
			}

			// Loads the reduced textures that are still in use again
			void MaxHeightTextures::RestoreTextures() noexcept(true)
			{
				using namespace EditorAPI::NiAPI;

				std::unordered_set<const void*> reduced;
				std::uint32_t count = 0;
				std::uint64_t bytes = 0;
				{
					const std::lock_guard lock(MaxHeightTexturesLock);
					reduced.swap(MaxHeightTexturesReduced);
					std::swap(count, MaxHeightTexturesCount);
					std::swap(bytes, MaxHeightTexturesBytes);
				}

				if (!count)
					return;

				// The editor has a list of all its textures
				std::vector<NiTexture*> textures;
				const auto section = reinterpret_cast<CRITICAL_SECTION*>(Common::ID(390242).Address());
				const auto vtable = NiSourceTexture::VTABLE.Address();

				EnterCriticalSection(section);
				for (auto it = *reinterpret_cast<NiTexture**>(Common::ID(104091).Address()); it; it = it->GetNext())
				{
					// Without its stream (0x40) it can't be loaded again
					if ((*reinterpret_cast<std::uintptr_t*>(it) != vtable) || !reduced.contains(it->GetTexture()) ||
						!*reinterpret_cast<void**>(reinterpret_cast<std::uintptr_t>(it) + 0x40))
						continue;

					// Hold it, unless it's being deleted at the moment
					const auto references = GetReferences(it);
					for (auto current = *references; current > 0;)
					{
						const auto previous = InterlockedCompareExchange(references, current + 1, current);
						if (previous == current)
						{
							textures.push_back(it);
							break;
						}
						current = previous;
					}
				}
				LeaveCriticalSection(section);

				const auto manager = *reinterpret_cast<void**>(Common::ID(6605).Address());
				for (auto texture : textures)
				{
					const auto old = texture->GetTexture();

					// Sets a new one, but doesn't release the old one
					fast_call<void>(Common::ID(360991).Address(), manager, texture);
					if (texture->GetTexture())
						fast_call<void>(Common::ID(250975).Address(), manager, old);
					else
						texture->SetTexture(old);

					if (!InterlockedDecrement(GetReferences(texture)))
						texture->DeleteThis();
				}

				_CONSOLE("Max height data: %u textures (%.1f GB) were loaded in a reduced size, %u of them are still in use and have been loaded again",
					count, bytes / (1024.0 * 1024.0 * 1024.0), static_cast<std::uint32_t>(textures.size()));
			}
		}
	}
}
