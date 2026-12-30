// Copyright © 2023-2025 aka CKPE team. All rights reserved.
// Contacts: <email:timencevaleksej@gmail.com>
// License: https://www.gnu.org/licenses/lgpl-3.0.html

#include <windows.h>
#include <libdeflate.h>
#include <intrin.h>
#include <algorithm>
#include <cfloat>
#include <cmath>
#include <CKPE.HardwareInfo.h>
#include <CKPE.Timer.h>
#include <CKPE.Asserts.h>
#include <CKPE.Application.h>
#include <CKPE.Common.Interface.h>
#include <CKPE.SkyrimSE.VersionLists.h>
#include <EditorAPI/B/BSTArray.h>
#include <EditorAPI/T/TESObjectLAND.h>
#include <EditorAPI/IDs.h>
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

			// The random numbers of the editor
			struct GrassRandom
			{
				std::uint32_t Unk00;
				std::uint32_t State[624];
				std::uint32_t Index;
				bool HasSeed;
			};

			// A type of grass that grows at a point of the ground
			struct GrassType
			{
				char pad00[0xC];
				float PositionRange;
				float HeightRange;
				float ColorRange;
				char pad18[0xA];
				bool FitToSlope;
			};

			struct GrassPoint_17
			{
				std::int32_t CellX;
				std::int32_t CellY;
				char pad08[0x8];
				EditorAPI::Forms::TESObjectLAND* Land;
				float* Position;
				GrassType* Type;
				float* Coverage; // 3x3
				float Density;
				float WaterDistance;
				std::uint32_t WaterType;
				float WaterHeight;
				std::uint32_t MinSlope;
				std::uint32_t MaxSlope;
			};
			static_assert(sizeof(GrassPoint_17) == 0x48);

			struct GrassPoint_15
			{
				std::int32_t CellX;
				std::int32_t CellY;
				char pad08[0x8];
				EditorAPI::Forms::TESObjectLAND* Land;
				float* Position;
				GrassType* Type;
				float* Coverage; // 3x3
				float WaterDistance;
				std::uint32_t WaterType;
				float WaterHeight;
				std::uint32_t MinSlope;
				std::uint32_t MaxSlope;
			};
			static_assert(sizeof(GrassPoint_15) == 0x48);

			inline static GrassRandom* (*GetGrassRandom)(void);
			inline static std::uint32_t (*NextGrassRandom)(GrassRandom*, std::uint32_t);
			inline static std::uint32_t (*GetMinGrassSize)(void*);
			inline static float (*GetCosine)(float);
			inline static std::uint16_t (*FloatToHalf)(float);
			inline static float (*HalfToFloat)(std::uint16_t);
			inline static bool (*GetGroundHeight)(void*, float*, float*);
			inline static bool (*GetGroundNormal)(void*, float*, float*, float*);
			inline static bool (*GetGroundColor)(void*, float*, float*);
			static void* pMinGrassSize = nullptr;
			static void** pTES = nullptr;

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
				SkipLandMesh  = false;
			}

			// Loads a cell if it's new, the editor builds its ground right after that
			static void LoadGridCellAtBorder(void* TES, std::int32_t X, std::int32_t Y, std::int32_t CellX,
				std::int32_t CellY) noexcept(true)
			{
				SkipLandMesh = false;
				LoadGridCell(TES, X, Y, CellX, CellY);
				SkipLandMesh = KeepOldGround && KeepGround[X][Y];
			}

			// The project uses fast floating-point math, but the grass has to be exactly the same as in the editor
#pragma float_control(precise, on, push)

			// The next random number of the editor, only the refill is left to the editor itself
			static std::uint32_t GetRandomNumber(GrassRandom* Random) noexcept(true)
			{
				if (!Random->HasSeed || !Random->Index)
					return NextGrassRandom(Random, 0xFFFFFFFF);

				auto Value		= Random->State[Random->Index];
				Random->Index	= (Random->Index + 1) % 624;

				Value ^= Value >> 11;
				Value ^= (Value << 7)  & 0x9D2C5680;
				Value ^= (Value << 15) & 0xEFC60000;
				return Value ^ (Value >> 18);
			}

			// From -1 to 1
			static float GetRandomFloat(GrassRandom* Random) noexcept(true)
			{
				return (static_cast<float>((std::int64_t)GetRandomNumber(Random)) * 4.656612873077393e-10f) - 1.f;
			}

			// The part of the ground (with sides of Size units) in which the position is, a border belongs to the previous one
			static std::int32_t GetLandPart(float Position, std::int32_t Size) noexcept(true)
			{
				const auto Part  = static_cast<std::int32_t>((Position / (float)Size));
				const auto Whole = static_cast<std::int32_t>(Position);
				return (Whole && !(Whole % Size)) ? (Part - 1) : Part;
			}

			static void NormalizeVector(EditorAPI::NiAPI::NiPoint3& Vector) noexcept(true)
			{
				const float LengthSq = Vector.Magnitude2();
				if (LengthSq <= 1e-12f) // эквивалент Length <= 1e-6f из оригинала
				{
					Vector = EditorAPI::NiAPI::NiPoint3(.0f, .0f, .0f);
					return;
				}

				__m128 len		= _mm_set_ss(LengthSq);
				__m128 rsqrt	= _mm_rsqrt_ss(len);
				// Одна итерация Ньютона-Рафсона для восстановления точности IEEE-754 float
				__m128 step		= _mm_mul_ss(_mm_mul_ss(_mm_set_ss(.5f), len), _mm_mul_ss(rsqrt, rsqrt));
				rsqrt			= _mm_mul_ss(rsqrt, _mm_sub_ss(_mm_set_ss(1.5f), step));

				Vector *= _mm_cvtss_f32(rsqrt);
			}

			// The height, the normal and the color of the ground, false if the position isn't in this cell
			static bool GetLandPoint(const EditorAPI::Forms::TESObjectLAND* Land, const float* Position, float& Height,
				float* Normal, float* Color) noexcept(true)
			{
				const auto Data = Land->GetLandData();
				if (!Data)
					return false;

				const auto CellX		= static_cast<float>(Data->gridCell.x) * 4096.f;
				const auto CellY		= static_cast<float>(Data->gridCell.y) * 4096.f;
				const auto BaseHeight	= Data->baseHeight;

				if ((CellX > Position[0]) || ((CellX + 4096.f) < Position[0]) ||
					(CellY > Position[1]) || ((CellY + 4096.f) < Position[1]))
					return false;

				// A cell has 2x2 parts, and a part has 16x16 squares with sides of 128 units
				const auto PartX	= GetLandPart(Position[0] - CellX, 2048);
				const auto PartY	= GetLandPart(Position[1] - CellY, 2048);
				const auto PartPosX	= Position[0] - (CellX + static_cast<float>(PartX * 2048));
				const auto PartPosY	= Position[1] - (CellY + static_cast<float>(PartY * 2048));
				const auto SquareX	= GetLandPart(PartPosX, 128);
				const auto SquareY	= GetLandPart(PartPosY, 128);
				const auto X		= Position[0] - ((CellX + static_cast<float>(PartX * 2048)) + static_cast<float>(SquareX * 128));
				const auto Y		= Position[1] - ((CellY + static_cast<float>(PartY * 2048)) + static_cast<float>(SquareY * 128));

				// A square has two triangles, the direction of the diagonal changes from one square to the next
				const auto First	= (PartX + 2 * PartY) * 289;
				const auto Corner	= SquareY * 17 + SquareX;
				const bool Diagonal	= ((SquareX + SquareY) & 1) != 0;
				const bool Upper	= Diagonal ? ((X + Y) > 128.0f) : (Y >= X);
				std::int32_t Vertices[3]{};

				if (Diagonal)
				{
					Vertices[0] = Upper ? (Corner + 18) : Corner;
					Vertices[1] = Corner + 1;
					Vertices[2] = Corner + 17;
				}
				else
				{
					Vertices[0] = Upper ? (Corner + 17) : (Corner + 1);
					Vertices[1] = Corner;
					Vertices[2] = Corner + 18;
				}

				const auto A = Data->Heights[static_cast<std::ptrdiff_t>(First) + Vertices[0]] + BaseHeight;
				const auto B = Data->Heights[static_cast<std::ptrdiff_t>(First) + Vertices[1]] + BaseHeight;
				const auto C = Data->Heights[static_cast<std::ptrdiff_t>(First) + Vertices[2]] + BaseHeight;

				if (!Diagonal)
					Height = (B + ((A - B) / 128.f) * (Upper ? Y : X)) + ((C - A) / 128.f) * (Upper ? X : Y);
				else if (Upper)
					Height = A - (((A - C) / 128.f) * (128.f - X) + ((A - B) / 128.f) * (128.f - Y));
				else
					Height = (A + ((B - A) / 128.f) * X) + ((C - A) / 128.f) * Y;

				// The normal and the color are those of the nearest vertex
				std::int32_t Nearest = Vertices[0];

				if (!((std::int32_t)Position[0] % 128) && !((std::int32_t)Position[1] % 128))
					Nearest = ((std::int32_t)PartPosY / 128) * 17 + ((std::int32_t)PartPosX / 128);
				else
				{
					const auto CenterX   = Position[0] - (CellX + 2048.f);
					const auto CenterY   = Position[1] - (CellY + 2048.f);
					auto NearestDistance = FLT_MAX;

					for (const std::int32_t Vertex : Vertices)
					{
						const auto DistanceX = static_cast<float>(PartX * 2048 - 2048 + (Vertex % 17) * 128) - CenterX;
						const auto DistanceY = static_cast<float>(PartY * 2048 - 2048 + (Vertex / 17) * 128) - CenterY;
						const auto Distance  = DistanceX * DistanceX + DistanceY * DistanceY;

						if (Distance < NearestDistance)
						{
							NearestDistance = Distance;
							Nearest         = Vertex;
						}
					}
				}

				const auto& VertexNormal = Data->VertexNormals[First + Nearest];
				Normal[0] = static_cast<float>(static_cast<std::int8_t>(VertexNormal.x)) / 127.f;
				Normal[1] = static_cast<float>(static_cast<std::int8_t>(VertexNormal.y)) / 127.f;
				Normal[2] = static_cast<float>(static_cast<std::int8_t>(VertexNormal.z)) / 127.f;
				NormalizeVector(*(EditorAPI::NiAPI::NiPoint3*)Normal);

				const auto& VertexColor = Data->Colors[static_cast<std::ptrdiff_t>(First) + Nearest];
				Color[0] = static_cast<float>(VertexColor.r) / 255.f;
				Color[1] = static_cast<float>(VertexColor.g) / 255.f;
				Color[2] = static_cast<float>(VertexColor.b) / 255.f;

				return true;
			}

			// Whether the grass may grow at this height, depending on the water of the cell
			template<typename T>
			static bool CheckGrassWater(const T* Point, float Height) noexcept(true)
			{
				const float Water = Point->WaterHeight;
				const float Distance = Point->WaterDistance;

				switch (Point->WaterType)
				{
				case 0: return Height >= (Water - Distance);
				case 1: return (Height >= Water) && (Height <= (Water + Distance));
				case 2: return Height <= (Water - Distance);
				case 3: return (Height <= Water) && (Height >= (Water - Distance));
				case 4: return (Height >= (Water + Distance)) || (Height <= (Water - Distance));
				case 5: return (Height <= (Water + Distance)) && (Height >= (Water - Distance));
				default: return true;
				}
			}

			// Places the grass of one type around a point of the ground and returns the number of blades
			template<typename T>
			static std::uint32_t PlaceGrass(void* GrassManager, const T* Point) noexcept(true)
			{
				const GrassType* Type = Point->Type;
				const float Size = static_cast<float>(*(std::uint32_t*)((std::uintptr_t)GrassManager + 0x80)) * 2.f;
				const std::uint32_t Count = (std::min)((std::uint32_t)(std::int64_t)(Size / Type->PositionRange),
					(std::uint32_t)(std::int64_t)(Size / static_cast<float>((std::int32_t)GetMinGrassSize(pMinGrassSize))));

				const float Scale = 1.f / static_cast<float>(Count);
				const float Step = (Size / static_cast<float>(Count)) / 2.f;
				const float MaxNormal = GetCosine((float)Point->MinSlope * .01745329238474369f);
				const float MinNormal = GetCosine((float)Point->MaxSlope * .01745329238474369f);
				// The positions are relative to a block of 12x12 cells
				const float BlockX = static_cast<float>((Point->CellX / 12) * 12) * 4096.f;
				const float BlockY = static_cast<float>((Point->CellY / 12) * 12) * 4096.f;

				auto Random = GetGrassRandom();
				auto Out = *(std::uint16_t**)((std::uintptr_t)GrassManager + 0x88);

				std::uint32_t Total = 0;
				for (std::uint32_t IndexX = 0; IndexX < Count; IndexX++)
				{
					const float OffsetX = static_cast<float>(IndexX + .5f);
					const float CoverageX = (OffsetX * 2.f) * Scale;
					const std::int32_t Column = static_cast<std::int32_t>(CoverageX);
					const float PartX = CoverageX - static_cast<float>(Column);

					for (std::uint32_t IndexY = 0; IndexY < Count; IndexY++)
					{
						const float OffsetY = static_cast<float>(IndexY) + .5f;
						const float CoverageY = (OffsetY * 2.f) * Scale;
						const std::int32_t Row = static_cast<std::int32_t>(CoverageY);
						const float PartY = CoverageY - static_cast<float>(Row);
						const float* Coverage = std::addressof(Point->Coverage[Row * 3 + Column]);
						const float Chance = (Coverage[0] * (1.f - PartX) + Coverage[1] * PartX) * (1.f - PartY) +
							(Coverage[3] * (1.f - PartX) + Coverage[4] * PartX) * PartY;

						float RawLimit = Chance * 32768.f;
						if constexpr (requires { Point->Density; })
							RawLimit *= Point->Density;

						const std::int32_t Limit = static_cast<std::int32_t>(RawLimit);

						if (!Limit || ((std::int32_t)(GetRandomNumber(Random) & 0x7FFF) >= Limit))
							continue;

						float X = Point->Position[0] + (OffsetX * Step) * 2.f;
						float Y = Point->Position[1] + (OffsetY * Step) * 2.f;
						X += GetRandomFloat(Random) * Step;
						Y += GetRandomFloat(Random) * Step;

						const std::uint16_t HalfX = FloatToHalf(X - BlockX);
						const std::uint16_t HalfY = FloatToHalf(Y - BlockY);

						float Position[3] = { HalfToFloat(HalfX) + BlockX, HalfToFloat(HalfY) + BlockY, 0.0f };
						float Height = .0f, Normal[3] = {}, Color[4] = {};

						if (!GetLandPoint(Point->Land, Position, Height, Normal, Color))
						{
							// In another cell
							if (!GetGroundHeight(*pTES, Position, &Height))
								continue;

							float VertexNormal[3] = {};
							GetGroundNormal(*pTES, Position, VertexNormal, Normal);
							GetGroundColor(*pTES, Position, Color);
						}

						if (!CheckGrassWater<T>(Point, Height) || (Normal[2] < MinNormal) || (Normal[2] > MaxNormal))
							continue;

						float Brightness = (Color[0] * .31f + Color[1] * .37f) + Color[2] * .32f;
						Brightness *= (1.f - Type->ColorRange) + (GetRandomFloat(Random) * .5f) * (Type->ColorRange / 2.f);
						if (Brightness >= 1.f)
							Brightness = .99f;
						else if (Brightness < .0f)
							Brightness = .0f;

						// A random rotation around the vertical axis
						const float Cos = GetRandomFloat(Random);
						const float Sin = std::sqrt(1.f - Cos * Cos);
						float Rotation[3][3] = { { Cos, -Sin, .0f },{ Sin, Cos, .0f },{ .0f, .0f, 1.f } };

						if (Type->FitToSlope)
						{
							const float AbsX = std::fabs(Normal[0]), AbsY = std::fabs(Normal[1]), AbsZ = std::fabs(Normal[2]);
							float Side[3]{};

							if ((AbsX <= AbsY) && (AbsX <= AbsZ))
								Side[0] = .0f, Side[1] = -Normal[2], Side[2] = Normal[1];
							else if ((AbsY <= AbsX) && (AbsY <= AbsZ))
								Side[0] = -Normal[2], Side[1] = .0f, Side[2] = Normal[0];
							else
								Side[0] = -Normal[1], Side[1] = Normal[0], Side[2] = .0f;

							NormalizeVector(*(EditorAPI::NiAPI::NiPoint3*)Side);

							const float Front[3] =
							{
								Side[1] * Normal[2] - Side[2] * Normal[1],
								Side[2] * Normal[0] - Side[0] * Normal[2],
								Side[0] * Normal[1] - Side[1] * Normal[0]
							};

							for (std::uint32_t i = 0; i < 3; i++)
							{
								Rotation[i][0] = (Front[i] * Cos + Side[i] * Sin) + Normal[i] * .0f;
								Rotation[i][1] = (Front[i] * -Sin + Side[i] * Cos) + Normal[i] * .0f;
								Rotation[i][2] = (Front[i] * .0f + Side[i] * .0f) + Normal[i];
							}
						}

						Out[0] = HalfX;
						Out[1] = HalfY;
						Out[2] = FloatToHalf(Height);
						Out[3] = FloatToHalf(Brightness);
						Out[4] = FloatToHalf(Rotation[0][0]);
						Out[5] = FloatToHalf(Rotation[0][1]);
						Out[6] = FloatToHalf(Rotation[0][2]);
						Out[7] = FloatToHalf(Rotation[2][1]);
						Out[8] = FloatToHalf(Rotation[1][0]);
						Out[9] = FloatToHalf(Rotation[1][1]);
						Out[10] = FloatToHalf(Rotation[1][2]);
						Out[11] = FloatToHalf(Rotation[2][2]);
						Out[12] = FloatToHalf(Rotation[2][0]);
						Out[13] = FloatToHalf(GetRandomFloat(Random) * Type->HeightRange);
						Out[14] = 0;
						Out[15] = 0;

						Out += 16;
						Total++;
					}
				}

				return Total;
			}
			

#pragma float_control(pop)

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
				// - Fix an unoptimized function bottleneck (PlaceGrass)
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
						IsHavokSimPaused							= (bool(*)())ID(488013).Address();
						GetLoadingQueue								= (void*(*)())ID(68181).Address();
						HasLoadingObjects							= (bool(*)(void*))ID(392622).Address();
						*(std::uintptr_t*)&UpdateScene				= object_update.WriteCall(&UpdateSceneAfterObject);
						*(std::uintptr_t*)&IOManager_PostProcess	= frame_postprocess.WriteCall(&IOManager_PostProcessFrame);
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
						*(std::uintptr_t*)&GetLandQuad			= land_quad.WriteCall(&GetLandQuadForMesh);
						*(std::uintptr_t*)&UpdateLandNormals	= land_normals.WriteCall(&UpdateLandNormalsForMesh);

						// The ground of a cell that is already loaded doesn't change at a cell border. For the normals at
						// its edges, the editor reads the cells around it from the plugin if they aren't loaded.
						const Relocation grid_cells(ID(318232), 0x6A3);
						const Relocation grid_cell(ID(162508), 0x154);

						if (grid_cells.BranchTargetTo(ID(162508)) && grid_cell.BranchTargetTo(ID(229566)))
						{
							GetGridSize							= (std::int32_t(*)(void*))ID(63926).Address();
							IsGridCellLoaded					= (bool(*)(void*, std::int32_t, std::int32_t))ID(322429).Address();
							*(std::uintptr_t*)&LoadGridCell		= grid_cell.WriteCall(&LoadGridCellAtBorder);
							*(std::uintptr_t*)&LoadGridCells	= grid_cells.WriteCall(&LoadGridCellsAtBorder);
						}
					}
				}

				// The editor places the grass of a new cell blade by blade, with dozens of small functions that aren't
				// optimized. The replacement gives the same grass, down to the last bit.
				{
					const bool newSite = VersionLists::GetEditorVersion() >= VersionLists::EDITOR_SKYRIM_SE_1_7_99_0;
					const Relocation place_grass(ID(495591), newSite ? 0x784 : 0x74C);

					if (place_grass.BranchTargetTo(ID(405063)))
					{
						GetGrassRandom		= (GrassRandom*(*)())EditorAPI::IDs::GrassUtil::GetGrassRandom.Address();
						NextGrassRandom		= (std::uint32_t(*)(GrassRandom*, std::uint32_t))EditorAPI::IDs::GrassUtil::NextGrassRandom.Address();
						GetMinGrassSize		= (std::uint32_t(*)(void*))EditorAPI::IDs::GrassUtil::GetMinGrassSize.Address();
						GetCosine			= (float(*)(float))EditorAPI::IDs::MathUtil::GetCosine.Address();
						FloatToHalf			= (std::uint16_t(*)(float))EditorAPI::IDs::MathUtil::FloatToHalf.Address();
						HalfToFloat			= (float(*)(std::uint16_t))EditorAPI::IDs::MathUtil::HalfToFloat.Address();
						GetGroundHeight		= (bool(*)(void*, float*, float*))ID(295590).Address();
						GetGroundNormal		= (bool(*)(void*, float*, float*, float*))ID(293029).Address();
						GetGroundColor		= (bool(*)(void*, float*, float*))ID(295593).Address();
						pMinGrassSize		= (void*)ID(203481).Address();
						pTES				= (void**)ID(43514).Address();

						if (newSite)
							place_grass.WriteCall(std::addressof(PlaceGrass<GrassPoint_17>));
						else
							place_grass.WriteCall(std::addressof(PlaceGrass<GrassPoint_15>));
					}
				}

				return true;
			}
		}
	}
}