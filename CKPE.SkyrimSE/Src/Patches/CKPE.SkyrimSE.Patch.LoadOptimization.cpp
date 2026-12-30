// Copyright © 2023-2025 aka CKPE team. All rights reserved.
// Contacts: <email:timencevaleksej@gmail.com>
// License: https://www.gnu.org/licenses/lgpl-3.0.html

#include <windows.h>
#include <libdeflate.h>
#include <intrin.h>
#include <CKPE.HardwareInfo.h>
#include <CKPE.Timer.h>
#include <CKPE.Asserts.h>
#include <CKPE.Application.h>
#include <CKPE.Common.Interface.h>
#include <CKPE.SkyrimSE.VersionLists.h>
#include <EditorAPI/B/BSTArray.h>
#include <Patches/CKPE.SkyrimSE.Patch.ProgressWindow.h>
#include <Patches/CKPE.SkyrimSE.Patch.LoadOptimization.h>

namespace CKPE
{
	namespace SkyrimSE
	{
		namespace Patch
		{
			namespace zlibDetail
			{
				constexpr static int32_t Z_OK = 0;
				constexpr static int32_t Z_STREAM_END = 1;
				constexpr static int32_t Z_NEED_DICT = 2;
				constexpr static int32_t Z_ERRNO = -1;
				constexpr static int32_t Z_STREAM_ERROR = -2;
				constexpr static int32_t Z_DATA_ERROR = -3;
				constexpr static int32_t Z_MEM_ERROR = -4;
				constexpr static int32_t Z_BUF_ERROR = -5;
				constexpr static int32_t Z_VERSION_ERROR = -6;

				typedef struct z_stream_s
				{
					uint8_t* next_in;
					uint32_t avail_in;
					uint32_t total_in;
					uint8_t* next_out;
					uint32_t avail_out;
					uint32_t total_out;
					const char* msg;
					struct internal_state* state;
				} z_stream, * z_streamp;

				using TInflate = int32_t(*)(z_streamp, int32_t) noexcept;
				TInflate Inflate;

				namespace Decompression
				{
					struct LibDeflate
					{
						// libdeflate no supported streaming, so...
						// In the case when libdeflate failed to work and ended with an error, 
						// we use the orginal function, as the results show, even if we ignore the registration of the stream as streaming, 
						// the total number of calls in 1k microseconds is half less when loading the save, unlike the original function, 
						// registering the stream as streaming is guaranteed to skip constant libdeflate attempts and it will reduce the time even more.
						// It is assumed that Fallout 4 does not often use block reads, or the size of the block itself is enough for one iteration.
						static int32_t Inflate(z_streamp a_stream, [[maybe_unused]] int32_t a_flush) noexcept
						{
							if (!a_stream) return Z_STREAM_ERROR;

							thread_local static bool streaming = false;

							// If the stream is registered as streaming, we call the original function....
							if (streaming)
							{
								auto ret = zlibDetail::Inflate(a_stream, a_flush);
								// If this was the last iteration, we are unregistering as streaming.
								if (ret == Z_STREAM_END) streaming = false;
								return ret;
							}

							// Just once is enough for the thread (without free)
							thread_local libdeflate_decompressor* decompressor = libdeflate_alloc_decompressor();
							if (!decompressor) return Z_MEM_ERROR;

							size_t inBytes = 0, outBytes = 0;
							libdeflate_result result = libdeflate_zlib_decompress_ex(decompressor, a_stream->next_in, a_stream->avail_in,
								a_stream->next_out, a_stream->avail_out, &inBytes, &outBytes);

							if (result == LIBDEFLATE_SUCCESS)
							{
								CKPE_ASSERT(outBytes < std::numeric_limits<uint32_t>::max());

								a_stream->next_in += (uint32_t)inBytes;
								a_stream->next_out += (uint32_t)outBytes;
								a_stream->avail_in = 0;
								a_stream->avail_out = 0;
								a_stream->total_in = (uint32_t)inBytes;
								a_stream->total_out = (uint32_t)outBytes;

								return Z_STREAM_END;
							}
							else
							{
								auto ret = zlibDetail::Inflate(a_stream, a_flush);
								// We register the stream only when there is more data.
								if (ret == Z_OK) streaming = true;
								return ret;
							}
						}
					};
				}
			}

			thread_local WIN32_FIND_DATAA CachedFileInfo;
			thread_local char CachedBasePath[MAX_PATH];
			thread_local bool CachedFileInfoValid;
			float* pProgress1 = nullptr;
			float* pProgress2 = nullptr;

			static bool sub_141589150(std::int64_t a1, uint32_t* a2) noexcept(true)
			{
				while (a1 && (*(std::uint32_t*)a1 != *a2))
					a1 = *(std::int64_t*)(a1 + 8);
				return a1 != 0;
			}

			inline static void (*UpdateProgressBar)(void);
			static void UpdateLoadProgressBar() noexcept(true)
			{
				static float lastPercent = 0.0f;

				// Only update every quarter percent, rather than every single form load
				float newPercent = ((*pProgress2) / (*pProgress1)) * 100.0f;
				if (abs(lastPercent - newPercent) <= 0.25f)
					return;

				ProgressWindow::Singleton->step();
				UpdateProgressBar();
				lastPercent = newPercent;
			}

			static std::uint32_t BSSystemDir_NextEntry(std::int64_t a1, bool* IsComplete)
			{
				auto& findHandle = *(HANDLE*)a1;
				auto findData = (LPWIN32_FIND_DATAA)(a1 + 8);
				auto& status = *(std::uint32_t*)(a1 + 0x24C);

				CachedFileInfoValid = true;

				if (findHandle == INVALID_HANDLE_VALUE)
				{
					// Attempting to iterate directory on an already invalid handle
					status = 6;
				}
				else if (findHandle)
				{
					*IsComplete = FindNextFileA(findHandle, findData) == FALSE;
					memcpy(&CachedFileInfo, findData, sizeof(WIN32_FIND_DATAA));

					if (*IsComplete)
						CachedFileInfoValid = false;
				}
				else
				{
					findHandle = FindFirstFileExA((LPCSTR)(a1 + 0x148), FindExInfoStandard, findData,
						FindExSearchNameMatch, nullptr, FIND_FIRST_EX_LARGE_FETCH);
					memcpy(&CachedFileInfo, findData, sizeof(WIN32_FIND_DATAA));

					strcpy_s(CachedBasePath, (LPCSTR)(a1 + 0x148));
					*strrchr(CachedBasePath, '\\') = '\0';

					// status = x ? EC_INVALID_PARAM : EC_NONE;
					status = (findHandle == INVALID_HANDLE_VALUE) ? 6 : 0;
				}

				if (status != 0)
					CachedFileInfoValid = false;

				return status;
			}

			static bool BSResource_LooseFileLocation_FileExists(const char* CanonicalFullPath, std::uint32_t* TotalSize)
			{
				WIN32_FILE_ATTRIBUTE_DATA fileInfo
				{
					.dwFileAttributes = INVALID_FILE_ATTRIBUTES
				};

				if (CachedFileInfoValid)
				{
					const static std::uint32_t cwdLength = GetCurrentDirectoryA(0, nullptr);
					const std::size_t filePathLen = strlen(CanonicalFullPath);
					const std::size_t basePathLen = strlen(CachedBasePath);

					if (filePathLen > cwdLength)
					{
						// Anything under "<CWD>\\Data\\data\\" will never be valid, so discard all calls with it
						if (!_strnicmp(CanonicalFullPath + cwdLength, "Data\\data\\", 10))
							return false;

						// Check if this file path matches the query from FindFirstFileExA
						if (filePathLen > basePathLen && !_stricmp(CanonicalFullPath + basePathLen, CachedFileInfo.cFileName))
						{
							fileInfo.dwFileAttributes = CachedFileInfo.dwFileAttributes;
							fileInfo.nFileSizeLow = CachedFileInfo.nFileSizeLow;
							fileInfo.nFileSizeHigh = CachedFileInfo.nFileSizeHigh;
						}
					}
				}

				if (fileInfo.dwFileAttributes == INVALID_FILE_ATTRIBUTES)
				{
					// Cache miss
					if (!GetFileAttributesExA(CanonicalFullPath, GetFileExInfoStandard, &fileInfo))
						return false;
				}

				if (fileInfo.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY)
					return false;

				// The game doesn't support files larger than 4GB
				if (fileInfo.nFileSizeHigh > 0)
				{
					_CONSOLE("Need to move to 64-bit file sizes. '%s' exceeds 4GB.", CanonicalFullPath);
					return false;
				}

				*TotalSize = fileInfo.nFileSizeLow;
				return true;
			}

			static bool BSResource_LooseFileLocation_FileExistsEx(const char* CanonicalFullPath, std::uint64_t* TotalSize)
			{
				WIN32_FILE_ATTRIBUTE_DATA fileInfo
				{
					.dwFileAttributes = INVALID_FILE_ATTRIBUTES
				};

				if (CachedFileInfoValid)
				{
					const static std::uint32_t cwdLength = GetCurrentDirectoryA(0, nullptr);
					const std::size_t filePathLen = strlen(CanonicalFullPath);
					const std::size_t basePathLen = strlen(CachedBasePath);

					if (filePathLen > cwdLength)
					{
						// Anything under "<CWD>\\Data\\data\\" will never be valid, so discard all calls with it
						if (!_strnicmp(CanonicalFullPath + cwdLength, "Data\\data\\", 10))
							return false;

						// Check if this file path matches the query from FindFirstFileExA
						if (filePathLen > basePathLen && !_stricmp(CanonicalFullPath + basePathLen, CachedFileInfo.cFileName))
						{
							fileInfo.dwFileAttributes = CachedFileInfo.dwFileAttributes;
							fileInfo.nFileSizeLow = CachedFileInfo.nFileSizeLow;
							fileInfo.nFileSizeHigh = CachedFileInfo.nFileSizeHigh;
						}
					}
				}

				if (fileInfo.dwFileAttributes == INVALID_FILE_ATTRIBUTES)
				{
					// Cache miss
					if (!GetFileAttributesExA(CanonicalFullPath, GetFileExInfoStandard, &fileInfo))
						return false;
				}

				if (fileInfo.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY)
					return false;

				*TotalSize = ((std::uint64_t)fileInfo.nFileSizeHigh << 32) | fileInfo.nFileSizeLow;
				return true;
			}

			static DWORD SearchArrayItem_SSE41(EditorAPI::BSTArray<void*>& _array, void*& _target,
				DWORD _start_index, [[maybe_unused]] std::int64_t Unused)
			{
				auto index = _start_index;
				auto data = (std::int64_t*)_array.data();

				const std::uint32_t comparesPerIter = 4;
				const std::uint32_t vectorizedIterations = (_array.size() - index) / comparesPerIter;

				//
				// Compare 4 pointers per iteration - use SIMD instructions to generate a bit mask. Set
				// bit 0 if 'array[i + 0]'=='target', set bit 1 if 'array[i + 1]'=='target', set bit X...
				//
				// AVX: mask = _mm256_movemask_pd(_mm256_castsi256_pd(_mm256_cmpeq_epi64(targets, _mm256_loadu_si256((__m256i *)&data[i]))));
				//
				const __m128i targets = _mm_set1_epi64x((std::int64_t)_target);

				for (std::uint32_t iter = 0; iter < vectorizedIterations; iter++)
				{
					__m128i test1 = _mm_cmpeq_epi64(targets, _mm_loadu_si128((__m128i*)&data[index + 0]));
					__m128i test2 = _mm_cmpeq_epi64(targets, _mm_loadu_si128((__m128i*)&data[index + 2]));

					int mask = _mm_movemask_pd(_mm_castsi128_pd(_mm_or_si128(test1, test2)));

					// if (target pointer found) { break into the remainder loop to get the index }
					if (mask != 0)
						break;

					index += comparesPerIter;
				}

				// Scan the rest 1-by-1
				for (; index < _array.size(); index++)
				{
					if (data[index] == (std::int64_t)_target)
						return index;
				}

				return 0xFFFFFFFF;
			}

			static DWORD SearchArrayItem(EditorAPI::BSTArray<void*>& _array, void*& _target,
				DWORD _start_index, [[maybe_unused]] std::int64_t Unused)
			{
				for (std::uint32_t i = _start_index; i < _array.size(); i++)
					if (_array[i] == _target)
						return i;

				return 0xFFFFFFFF;
			}

			inline static void (*IOManager_PostProcess)(void*);
			inline static void (*UpdateScene)(void*);
			inline static bool (*IsHavokSimPaused)(void);
			inline static void* (*GetLoadingQueue)(void);
			inline static bool (*HasLoadingObjects)(void*);
			thread_local static bool SkipSceneUpdate = false;
			thread_local static void* SkippedSceneUpdate = nullptr;
			static std::uint64_t LastFinishedObject = 0;
			inline static void* (*GetLandQuad)(void*, std::uint32_t);
			inline static void (*UpdateLandNormals)(void*);
			thread_local static bool LandNormalsUpdated = false;

			// The largest grid of loaded cells (uGridsToLoad) for which the ground of the old cells is kept
			constexpr static std::int32_t MaxGridSize = 32;

			inline static std::int32_t (*GetGridSize)(void*);
			inline static bool (*IsGridCellLoaded)(void*, std::int32_t, std::int32_t);
			inline static void (*LoadGridCells)(void*);
			inline static void (*LoadGridCell)(void*, std::int32_t, std::int32_t, std::int32_t, std::int32_t);
			thread_local static bool KeepGround[MaxGridSize][MaxGridSize];
			thread_local static bool KeepOldGround = false;
			thread_local static bool SkipLandMesh = false;

			// Finishes the objects that have been loaded in the background, once per frame
			static void IOManager_PostProcessFrame(void* IOManager) noexcept(true)
			{
				// The longest time (in seconds) for a frame, the editor itself stops after 2 ms or one object
				constexpr static double timeLimit = 0.008;
				// How often to check for new objects
				constexpr static double timeStep = 0.00025;

				Timer timer;
				timer.Start();

				SkipSceneUpdate = true;
				SkippedSceneUpdate = nullptr;
				IOManager_PostProcess(IOManager);

				// The background thread has to wait for the renderer while a frame is being drawn (incl. VSync),
				// so give it some time here, but only as long as new objects are coming.
				while ((timer.Get() < timeLimit) && ((GetTickCount64() - LastFinishedObject) < 1000) &&
					HasLoadingObjects(GetLoadingQueue()))
				{
					const double nextCheck = timer.Get() + timeStep;
					while (timer.Get() < nextCheck)
						SwitchToThread();

					IOManager_PostProcess(IOManager);
				}

				SkipSceneUpdate = false;

				// One update for all the objects, the frame does it itself only while the Havok simulation is running
				if (SkippedSceneUpdate && IsHavokSimPaused())
					UpdateScene(SkippedSceneUpdate);
			}

			// Updates the whole scene after each finished object
			static void UpdateSceneAfterObject(void* RenderWindow) noexcept(true)
			{
				LastFinishedObject = GetTickCount64();

				if (SkipSceneUpdate)
					SkippedSceneUpdate = RenderWindow;
				else
					UpdateScene(RenderWindow);
			}

			// The ground mesh of a cell is built in four parts, starting with part 0
			static void* GetLandQuadForMesh(void* Land, std::uint32_t Quad) noexcept(true)
			{
				// The editor goes on with the next part if there is none
				if (SkipLandMesh)
				{
					if (Quad == 3)
						SkipLandMesh = false;

					return nullptr;
				}

				if (!Quad)
					LandNormalsUpdated = false;

				return GetLandQuad(Land, Quad);
			}

			// Calculates the normals of the whole cell, not only of the current part
			static void UpdateLandNormalsForMesh(void* Land) noexcept(true)
			{
				if (LandNormalsUpdated)
					return;

				UpdateLandNormals(Land);
				LandNormalsUpdated = true;
			}

			// Loads the new cells after the camera has crossed a cell border
			static void LoadGridCellsAtBorder(void* TES) noexcept(true)
			{
				void* Grid = *(void**)((std::uintptr_t)TES + 0x70);
				const std::int32_t Size = GetGridSize(Grid);

				if (Size <= MaxGridSize)
				{
					for (std::int32_t X = 0; X < Size; X++)
						for (std::int32_t Y = 0; Y < Size; Y++)
							KeepGround[X][Y] = true;

					for (std::int32_t X = 0; X < Size; X++)
						for (std::int32_t Y = 0; Y < Size; Y++)
						{
							if (IsGridCellLoaded(Grid, X, Y))
								continue;

							// Without a new cell, everything is built again as before
							KeepOldGround = true;

							// The cells next to a new cell need it too, the new cell may not have existed before
							for (std::int32_t NearX = X - 1; NearX <= X + 1; NearX++)
								for (std::int32_t NearY = Y - 1; NearY <= Y + 1; NearY++)
									if ((NearX >= 0) && (NearX < Size) && (NearY >= 0) && (NearY < Size))
										KeepGround[NearX][NearY] = false;
						}
				}

				LoadGridCells(TES);

				KeepOldGround = false;
				SkipLandMesh = false;
			}

			// Loads a cell if it's new, the editor builds its ground right after that
			static void LoadGridCellAtBorder(void* TES, std::int32_t X, std::int32_t Y, std::int32_t CellX,
				std::int32_t CellY) noexcept(true)
			{
				SkipLandMesh = false;
				LoadGridCell(TES, X, Y, CellX, CellY);
				SkipLandMesh = KeepOldGround && KeepGround[X][Y];
			}

			LoadOptimization::LoadOptimization() : Common::Patch()
			{
				SetName("Load Optimization");
			}

			bool LoadOptimization::HasOption() const noexcept(true)
			{
				return false;
			}

			const char* LoadOptimization::GetOptionName() const noexcept(true)
			{
				return nullptr;
			}

			bool LoadOptimization::HasDependencies() const noexcept(true)
			{
				return true;
			}

			std::vector<std::string> LoadOptimization::GetDependencies() const noexcept(true)
			{
				return { "Progress Window" };
			}

			bool LoadOptimization::SupportsAddressLibrary() const noexcept(true)
			{
				return true;
			}

			bool LoadOptimization::DoQuery() const noexcept(true)
			{
				return VersionLists::GetEditorVersion() <= VersionLists::EDITOR_SKYRIM_SE_LAST;
			}

			bool LoadOptimization::DoActive([[maybe_unused]] Common::RelocatorDB::PatchDB* db) noexcept(true)
			{
				using namespace Common;

				//
				// Plugin loading optimizations:
				//
				// - Fix an unoptimized function bottleneck (SearchArrayItem) (Large ESP files only)
				// - Fix an unoptimized function bottleneck (sub_1415D5640)
				// - Eliminate millions of calls to update the progress dialog, instead only updating 400 times (0% -> 100%)
				// - Replace old zlib decompression code with optimized libdeflate
				// - Cache results from FindFirstFile when GetFileAttributesExA is called immediately after 
				// (BSSystemDir__NextEntry, BSResource__LooseFileLocation__FileExists)
				//
				// Cell loading optimizations:
				//
				// - Shorten the pause between the checks while the editor waits for the objects of a cell (IOManager)
				// - Update the scene once per frame instead of after each object that has been loaded in the background
				// - Calculate the ground normals of a cell once instead of four times
				// - Build only the ground of the new cells and the ones next to them when the camera crosses a cell border
				//

				// Utilize SSE4.1 instructions if available
				if (HardwareInfo::CPU::HasSupportSSE41())
					Relocation(ID(659271)).WriteJump(&SearchArrayItem_SSE41);
				else
					Relocation(ID(659271)).WriteJump(&SearchArrayItem);

				pProgress1 = Relocation<float*>(ID(576989)).Get();
				pProgress2 = Relocation<float*>(ID(434988)).Get();
				UpdateProgressBar = (void(*)())ID(348345).Address();
				Relocation(ID(569755)).WriteJump(&sub_141589150);
				Relocation(ID(277090), Offset{ 0xACE, 0xACE, 0xB4A }).Write({ 0xB9, 0x90, 0x01, 0x00, 0x00, 0x90 });
				Relocation(ID(212311), 0x323).WriteCall(&UpdateLoadProgressBar);
				*(std::uintptr_t*)&zlibDetail::Inflate = 
					Relocation(ID(201371)).WriteJump(&zlibDetail::Decompression::LibDeflate::Inflate);
				Relocation(ID(594351)).WriteJump(&BSSystemDir_NextEntry);
				
				if (VersionLists::GetEditorVersion() <= VersionLists::EDITOR_SKYRIM_SE_1_6_438)
					Relocation(ID(555396)).WriteJump(&BSResource_LooseFileLocation_FileExists);
				else
					Relocation(ID(555396)).WriteJump(&BSResource_LooseFileLocation_FileExistsEx);

				// While the editor waits for the objects of a cell, IOManager sleeps 50 ms between the checks, even if
				// the objects are ready much earlier. 1 ms is enough, the editor itself uses it at the end of the wait.
				// Verified on 1.7.99 only.
				if (VersionLists::GetEditorVersion() == VersionLists::EDITOR_SKYRIM_SE_1_7_99_0)
					Relocation(ID(929770), 0x302).Write({ 0x01 });

				// With "Allow Render Window Background Loading" the editor updates the whole scene after each finished
				// object. In a big scene there is only enough time for one object per frame. One update per frame is
				// enough, and the editor skips it itself while it waits for all the objects.
				// Verified on 1.7.99 only.
				if (VersionLists::GetEditorVersion() == VersionLists::EDITOR_SKYRIM_SE_1_7_99_0)
				{
					const Relocation frame_postprocess(ID(290283), 0x22F);
					const Relocation object_update(ID(551058), 0x244);

					if (frame_postprocess.BranchTargetTo(ID(959457)) && object_update.BranchTargetTo(ID(597190)))
					{
						IsHavokSimPaused = (bool(*)())ID(488013).Address();
						GetLoadingQueue = (void*(*)())ID(68181).Address();
						HasLoadingObjects = (bool(*)(void*))ID(392622).Address();
						*(std::uintptr_t*)&UpdateScene = object_update.WriteCall(&UpdateSceneAfterObject);
						*(std::uintptr_t*)&IOManager_PostProcess = frame_postprocess.WriteCall(&IOManager_PostProcessFrame);
					}
				}

				// The editor builds the ground of all the loaded cells again when the camera crosses a cell border.
				// For each of the four parts of a cell, it calculates the normals of the whole cell and of the cells
				// around it. The result is always the same, so once per cell is enough.
				// Verified on 1.7.99 only.
				if (VersionLists::GetEditorVersion() == VersionLists::EDITOR_SKYRIM_SE_1_7_99_0)
				{
					const Relocation land_quad(ID(352788), 0xC4);
					const Relocation land_normals(ID(352788), 0x200);

					if (land_quad.BranchTargetTo(ID(51199)) && land_normals.BranchTargetTo(ID(338306)))
					{
						*(std::uintptr_t*)&GetLandQuad = land_quad.WriteCall(&GetLandQuadForMesh);
						*(std::uintptr_t*)&UpdateLandNormals = land_normals.WriteCall(&UpdateLandNormalsForMesh);

						// The ground of a cell that is already loaded doesn't change at a cell border. For the normals at
						// its edges, the editor reads the cells around it from the plugin if they aren't loaded.
						const Relocation grid_cells(ID(318232), 0x6A3);
						const Relocation grid_cell(ID(162508), 0x154);

						if (grid_cells.BranchTargetTo(ID(162508)) && grid_cell.BranchTargetTo(ID(229566)))
						{
							GetGridSize = (std::int32_t(*)(void*))ID(63926).Address();
							IsGridCellLoaded = (bool(*)(void*, std::int32_t, std::int32_t))ID(322429).Address();
							*(std::uintptr_t*)&LoadGridCell = grid_cell.WriteCall(&LoadGridCellAtBorder);
							*(std::uintptr_t*)&LoadGridCells = grid_cells.WriteCall(&LoadGridCellsAtBorder);
						}
					}
				}

				return true;
			}
		}
	}
}