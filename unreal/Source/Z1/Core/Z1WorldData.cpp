#include "Core/Z1WorldData.h"
#include "Z1World.h"
#include "Dom/JsonObject.h"
#include "Dom/JsonValue.h"
#include "Misc/Compression.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"

namespace
{
	double Num(const TSharedPtr<FJsonObject>& O, const TCHAR* Field, double Default = 0)
	{
		double V = Default;
		O->TryGetNumberField(Field, V);
		return V;
	}
	FString Str(const TSharedPtr<FJsonObject>& O, const TCHAR* Field)
	{
		FString V;
		O->TryGetStringField(Field, V);
		return V;
	}
	bool Gunzip(const FString& File, int32 RawBytes, TArray<uint8>& Out)
	{
		TArray<uint8> Packed;
		if (!FFileHelper::LoadFileToArray(Packed, *File)) return false;
		Out.SetNumUninitialized(RawBytes);
		return FCompression::UncompressMemory(NAME_Gzip, Out.GetData(), RawBytes, Packed.GetData(), Packed.Num());
	}
}

bool Z1WorldLoader::Load(const FString& Dir, z1::World& Rules, FZ1WorldData& Data, FString& Error)
{
	auto Fail = [&Error, &Dir](const TCHAR* What)
	{
		Error = FString::Printf(TEXT("%s in %s. Run: node tools/unreal-export.mjs"), What, *Dir);
		return false;
	};

	FString Text;
	TSharedPtr<FJsonObject> Meta;
	if (!FFileHelper::LoadFileToString(Text, *(Dir / TEXT("world.json")))) return Fail(TEXT("world.json is missing"));
	if (!FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Text), Meta) || !Meta.IsValid()) return Fail(TEXT("world.json is damaged"));

	Rules.Seed = static_cast<uint32>(Num(Meta, TEXT("seed")));

	TArray<uint8> Raw;
	if (!FFileHelper::LoadFileToArray(Raw, *(Dir / TEXT("height.bin"))) || Raw.Num() != z1::TN * z1::TN * 4) return Fail(TEXT("height.bin is missing or damaged"));
	Rules.Height.assign(reinterpret_cast<const float*>(Raw.GetData()), reinterpret_cast<const float*>(Raw.GetData()) + z1::TN * z1::TN);

	Rules.Buildings.clear();
	for (const TSharedPtr<FJsonValue>& V : Meta->GetArrayField(TEXT("buildings")))
	{
		const TSharedPtr<FJsonObject> O = V->AsObject();
		z1::Building B;
		B.Id = static_cast<int32>(Num(O, TEXT("id")));
		B.Type = TCHAR_TO_UTF8(*Str(O, TEXT("type")));
		B.Cx = static_cast<int32>(Num(O, TEXT("cx")));
		B.Cz = static_cast<int32>(Num(O, TEXT("cz")));
		B.W = static_cast<int32>(Num(O, TEXT("w")));
		B.D = static_cast<int32>(Num(O, TEXT("d")));
		B.Floors = static_cast<int32>(Num(O, TEXT("floors")));
		B.Face = static_cast<int32>(Num(O, TEXT("face")));
		B.Seed = static_cast<uint32>(Num(O, TEXT("seed")));
		B.BaseY = Num(O, TEXT("y"));
		B.NodeBase = static_cast<int32>(Num(O, TEXT("nodeBase")));
		Rules.Buildings.push_back(B);
	}

	TArray<uint8> TreeRaw;
	const int32 TreeCount = static_cast<int32>(Num(Meta, TEXT("treeCount")));
	if (!FFileHelper::LoadFileToArray(TreeRaw, *(Dir / TEXT("trees.bin"))) || TreeRaw.Num() != TreeCount * 24) return Fail(TEXT("trees.bin is missing or damaged"));
	const float* T = reinterpret_cast<const float*>(TreeRaw.GetData());
	Rules.Trees.clear();
	Rules.Trees.reserve(TreeCount);
	for (int32 I = 0; I < TreeCount; ++I, T += 6)
	{
		z1::Tree Tree;
		Tree.Id = I;
		Tree.X = T[0]; Tree.Y = T[1]; Tree.Z = T[2]; Tree.S = T[3]; Tree.Rot = T[4];
		Tree.Kind = static_cast<uint8>(T[5]);
		Rules.Trees.push_back(Tree);
	}

	const TSharedPtr<FJsonObject> Nav = Meta->GetObjectField(TEXT("nav"));
	Rules.NodeCount = static_cast<int32>(Num(Nav, TEXT("nodes")));
	TArray<uint8> NavRaw;
	if (!Gunzip(Dir / TEXT("nav.bin.gz"), static_cast<int32>(Num(Nav, TEXT("rawBytes"))), NavRaw)
		|| !Rules.LoadNav(NavRaw.GetData(), NavRaw.Num())) return Fail(TEXT("nav.bin.gz is missing or damaged"));
	Rules.Links.clear();
	for (const TSharedPtr<FJsonValue>& V : Nav->GetArrayField(TEXT("links")))
	{
		const TArray<TSharedPtr<FJsonValue>>& Pair = V->AsArray();
		if (Pair.Num() == 2) Rules.Links[static_cast<int32>(Pair[0]->AsNumber())] = static_cast<int32>(Pair[1]->AsNumber());
	}
	Rules.IndexTrees();

	auto Pos = [](const TSharedPtr<FJsonObject>& O) { return FVector(Num(O, TEXT("x")), Num(O, TEXT("y")), Num(O, TEXT("z"))); };
	for (const TSharedPtr<FJsonValue>& V : Meta->GetArrayField(TEXT("cars")))
	{
		const TSharedPtr<FJsonObject> O = V->AsObject();
		Data.Cars.Add({Str(O, TEXT("model")), Pos(O), Num(O, TEXT("rot"))});
	}
	for (const TSharedPtr<FJsonValue>& V : Meta->GetArrayField(TEXT("props")))
	{
		const TSharedPtr<FJsonObject> O = V->AsObject();
		Data.Props.Add({Str(O, TEXT("model")), Pos(O), Num(O, TEXT("rot")), Num(O, TEXT("s"), 1)});
	}
	for (const TSharedPtr<FJsonValue>& V : Meta->GetArrayField(TEXT("rocks")))
	{
		const TSharedPtr<FJsonObject> O = V->AsObject();
		Data.Rocks.Add({Pos(O), Num(O, TEXT("s"), 1), Num(O, TEXT("rot"))});
	}
	for (const TSharedPtr<FJsonValue>& V : Meta->GetArrayField(TEXT("sites")))
	{
		const TSharedPtr<FJsonObject> O = V->AsObject();
		Data.Sites.Add({Str(O, TEXT("id")), Str(O, TEXT("name")), Str(O, TEXT("kind")), Pos(O), Num(O, TEXT("r"))});
	}
	const TArray<TSharedPtr<FJsonValue>>* Landmarks = nullptr;
	if (Meta->TryGetArrayField(TEXT("landmarks"), Landmarks))
	{
		for (const TSharedPtr<FJsonValue>& V : *Landmarks)
		{
			const TSharedPtr<FJsonObject> O = V->AsObject();
			Data.Landmarks.Add({Str(O, TEXT("kind")), Pos(O), Num(O, TEXT("half"), 2)});
		}
	}
	const TArray<TSharedPtr<FJsonValue>>* Roads = nullptr;
	if (Meta->TryGetArrayField(TEXT("roads"), Roads))
	{
		for (const TSharedPtr<FJsonValue>& V : *Roads)
		{
			const TSharedPtr<FJsonObject> O = V->AsObject();
			FZ1Road Road;
			Road.Kind = Str(O, TEXT("kind"));
			Road.Half = Num(O, TEXT("half"));
			for (const TSharedPtr<FJsonValue>& P : O->GetArrayField(TEXT("pts")))
			{
				const TArray<TSharedPtr<FJsonValue>>& Pair = P->AsArray();
				if (Pair.Num() == 2) Road.Points.Add(FVector2D(Pair[0]->AsNumber(), Pair[1]->AsNumber()));
			}
			Data.Roads.Add(Road);
		}
	}
	const TSharedPtr<FJsonObject> Lake = Meta->GetObjectField(TEXT("lake"));
	Data.LakeCentre = FVector2D(Num(Lake, TEXT("x")), Num(Lake, TEXT("z")));
	Data.LakeRadius = Num(Lake, TEXT("r"));
	if (!Gunzip(Dir / TEXT("surface.bin.gz"), z1::MAP_N * z1::MAP_N, Data.Surface)) return Fail(TEXT("surface.bin.gz is missing or damaged"));
	return true;
}
