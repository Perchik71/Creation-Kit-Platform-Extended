// Copyright © 2027 aka CKPE team. All rights reserved.
// Contacts: <email:timencevaleksej@gmail.com>
// License: https://www.gnu.org/licenses/lgpl-3.0.html

#pragma once

#include <CKPE.Common.Patch.h>

namespace CKPE
{
	namespace SkyrimSE
	{
		namespace Patch
		{
			class MaxHeightTextures : public Common::Patch
			{
				MaxHeightTextures(const MaxHeightTextures&) = delete;
				MaxHeightTextures& operator=(const MaxHeightTextures&) = delete;

				static void CloseWorldspace();
				static void RestoreTextures() noexcept(true);
			protected:
				virtual bool DoActive([[maybe_unused]] Common::RelocatorDB::PatchDB* db) noexcept(true);
				virtual bool DoQuery() const noexcept(true);
			public:
				MaxHeightTextures();

				virtual bool HasOption() const noexcept(true);
				virtual const char* GetOptionName() const noexcept(true);
				virtual bool HasDependencies() const noexcept(true);
				virtual std::vector<std::string> GetDependencies() const noexcept(true);
				bool SupportsAddressLibrary() const noexcept(true) override;

				// True while the max height data of a worldspace is being generated
				[[nodiscard]] static bool IsGenerating() noexcept(true);
				static void Generate(void* World);
				static void UnloadAll(void* TES);
				static std::int32_t CreateTexture(void* Device, const std::uint32_t* Header, const void* Data,
					std::size_t Size, void** Texture, std::size_t MaxSize, std::int32_t ForceSRGB);
			};
		}
	}
}
