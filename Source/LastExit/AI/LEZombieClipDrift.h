#pragma once

// Written by Tools/zombie/export_anims.py: the smoothed horizontal hips path of each clip that moves the body (staggers,
// falls, get-ups, deaths), in mesh space (X = the zombie's left, Y = forward, cm), every Step seconds. The clip stays on
// the spot; the game moves the capsule along this path.

#include "CoreMinimal.h"

namespace LEZombieDrift
{
	struct FClip
	{
		float Step = 0.1f;
		float Length = 0.f;
		TArray<FVector2f> Points;
	};

	inline const FClip* Find(FName ClipName)
	{
		static const TMap<FName, FClip> Clips = []()
		{
			TMap<FName, FClip> M;
			auto Add = [&M](const TCHAR* Name, float Length, std::initializer_list<FVector2f> Points)
			{
				FClip C;
				C.Length = Length;
				C.Points = Points;
				M.Add(FName(Name), MoveTemp(C));
			};
			Add(TEXT("A_Z_Stagger_Back"), 1.467f, { {0.0f, 0.0f}, {-1.2f, -5.5f}, {-2.4f, -15.9f}, {-2.8f, -29.3f}, {-1.0f, -44.7f}, {1.2f, -59.9f}, {0.0f, -72.3f}, {-2.9f, -82.2f}, {-3.6f, -89.3f}, {-1.8f, -94.7f}, {0.2f, -98.1f}, {0.8f, -99.0f}, {0.8f, -99.0f}, {0.7f, -99.0f}, {0.5f, -99.0f}, {0.3f, -99.0f} });
			Add(TEXT("A_Z_Stagger_Front"), 1.533f, { {0.0f, 0.0f}, {-1.2f, 6.4f}, {-2.4f, 18.3f}, {-2.8f, 33.7f}, {-1.0f, 51.4f}, {1.2f, 68.9f}, {0.0f, 83.1f}, {-2.9f, 94.5f}, {-3.6f, 102.7f}, {-1.8f, 108.9f}, {0.2f, 112.8f}, {0.8f, 113.8f}, {0.8f, 113.8f}, {0.7f, 113.8f}, {0.6f, 113.8f}, {0.4f, 113.8f}, {0.4f, 113.8f} });
			Add(TEXT("A_Z_Fall_Back"), 1.700f, { {0.0f, 0.0f}, {-0.9f, -4.4f}, {-1.2f, -11.3f}, {-1.2f, -19.8f}, {-1.2f, -29.2f}, {-1.0f, -39.9f}, {-0.5f, -50.9f}, {0.1f, -60.7f}, {0.7f, -67.4f}, {0.8f, -69.7f}, {0.8f, -70.6f}, {0.8f, -71.0f}, {0.8f, -71.1f}, {0.8f, -71.1f}, {0.8f, -71.1f}, {0.8f, -71.1f}, {0.8f, -71.1f}, {0.8f, -71.1f} });
			Add(TEXT("A_Z_Fall_Front"), 1.733f, { {0.0f, 0.0f}, {-0.8f, 4.3f}, {-1.2f, 10.7f}, {-1.3f, 18.7f}, {-1.3f, 27.5f}, {-1.4f, 35.9f}, {-1.9f, 44.1f}, {-2.4f, 53.9f}, {-3.0f, 65.5f}, {-3.3f, 71.6f}, {-3.3f, 72.9f}, {-3.3f, 73.1f}, {-3.3f, 73.1f}, {-3.3f, 73.1f}, {-3.3f, 73.1f}, {-3.3f, 73.1f}, {-3.3f, 73.1f}, {-3.3f, 73.1f}, {-3.3f, 73.1f} });
			Add(TEXT("A_Z_Fall_Side"), 1.733f, { {0.0f, 0.0f}, {3.2f, -0.0f}, {8.2f, -0.1f}, {14.6f, -0.7f}, {21.9f, -1.6f}, {29.6f, -2.7f}, {37.7f, -4.1f}, {45.4f, -5.1f}, {51.9f, -5.8f}, {53.8f, -6.0f}, {53.8f, -6.0f}, {53.8f, -6.0f}, {53.8f, -6.0f}, {53.8f, -6.0f}, {53.8f, -6.0f}, {53.8f, -6.0f}, {53.8f, -6.0f}, {53.8f, -6.0f}, {53.8f, -6.0f} });
			Add(TEXT("A_Z_GetUp_Back"), 3.800f, { {0.0f, 0.0f}, {0.0f, 0.0f}, {0.0f, 0.0f}, {0.0f, 0.0f}, {0.0f, 0.0f}, {0.0f, 0.0f}, {0.0f, 0.0f}, {0.0f, 0.0f}, {0.0f, 0.0f}, {0.0f, 0.0f}, {0.0f, 0.0f}, {0.0f, 0.0f}, {0.0f, 0.0f}, {0.2f, 0.2f}, {1.5f, 2.0f}, {4.2f, 5.9f}, {7.3f, 10.2f}, {9.4f, 13.2f}, {9.6f, 13.9f}, {8.1f, 13.5f}, {5.9f, 12.8f}, {4.0f, 12.3f}, {3.1f, 12.0f}, {3.0f, 12.0f}, {3.0f, 12.0f}, {2.7f, 12.1f}, {1.4f, 12.6f}, {-0.5f, 13.4f}, {-2.4f, 14.4f}, {-3.6f, 15.5f}, {-3.6f, 16.6f}, {-2.4f, 17.8f}, {-0.9f, 19.0f}, {-0.1f, 20.0f}, {-0.0f, 20.6f}, {-0.0f, 21.1f}, {-0.1f, 21.6f}, {-0.3f, 21.9f}, {-0.4f, 22.0f} });
			Add(TEXT("A_Z_GetUp_Front"), 3.700f, { {0.0f, 0.0f}, {0.0f, 0.0f}, {0.0f, 0.0f}, {0.0f, 0.0f}, {0.0f, 0.0f}, {0.2f, 0.0f}, {0.6f, 0.0f}, {0.9f, -0.0f}, {1.0f, -0.4f}, {1.0f, -2.0f}, {1.0f, -4.0f}, {1.0f, -5.6f}, {1.0f, -6.0f}, {1.0f, -6.0f}, {1.0f, -6.3f}, {1.1f, -9.2f}, {1.3f, -15.0f}, {1.7f, -20.8f}, {2.0f, -23.5f}, {2.6f, -22.6f}, {3.3f, -19.7f}, {4.1f, -16.3f}, {4.7f, -13.4f}, {5.0f, -12.2f}, {5.0f, -12.0f}, {4.9f, -12.0f}, {4.3f, -11.6f}, {2.9f, -10.8f}, {1.4f, -9.7f}, {0.3f, -8.6f}, {0.5f, -7.3f}, {2.0f, -5.9f}, {3.5f, -4.5f}, {4.0f, -3.7f}, {4.0f, -3.0f}, {3.9f, -2.5f}, {3.8f, -2.2f}, {3.6f, -2.0f} });
			Add(TEXT("A_Z_GetUp_Side"), 3.600f, { {0.0f, 0.0f}, {0.0f, 0.0f}, {0.0f, 0.0f}, {0.0f, 0.0f}, {0.0f, 0.0f}, {0.0f, 0.2f}, {0.0f, 0.6f}, {0.0f, 1.1f}, {0.0f, 1.6f}, {0.0f, 1.9f}, {0.0f, 2.0f}, {0.0f, 2.0f}, {-0.0f, 2.2f}, {-0.2f, 3.5f}, {-0.7f, 6.2f}, {-1.3f, 9.3f}, {-1.8f, 11.4f}, {-2.2f, 11.7f}, {-2.5f, 10.6f}, {-2.7f, 9.1f}, {-2.9f, 7.7f}, {-3.0f, 7.1f}, {-3.0f, 7.0f}, {-3.0f, 7.0f}, {-2.9f, 7.3f}, {-2.8f, 7.9f}, {-2.6f, 8.9f}, {-2.3f, 9.9f}, {-1.9f, 11.0f}, {-0.7f, 12.4f}, {0.9f, 13.9f}, {1.9f, 14.9f}, {2.0f, 15.6f}, {2.0f, 16.2f}, {1.9f, 16.6f}, {1.7f, 16.9f}, {1.6f, 17.0f} });
			return M;
		}();
		return Clips.Find(ClipName);
	}
}
