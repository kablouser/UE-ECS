// Copyright Epic Games, Inc. All Rights Reserved.

#include "ECS.h"

DEFINE_LOG_CATEGORY_STATIC(LogECS, Display, All);

#define LOCTEXT_NAMESPACE "FECSModule"
#undef LOCTEXT_NAMESPACE
IMPLEMENT_MODULE(FECSModule, ECS)

UE_DISABLE_OPTIMIZATION
void UECSSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
	checkCode(RunChecks());
	UE_LOG(LogECS, Display, TEXT("UECSSubsystem::Initialize"));
}

void UECSSubsystem::Deinitialize()
{
	UE_LOG(LogECS, Display, TEXT("UECSSubsystem::Deinitialize"));
}

void UECSSubsystem::RunChecks()
{
	{
		uint32 HashFloat = std::GetTypeHash(std::type_index(typeid(float)));
		uint32 HashInt32 = std::GetTypeHash(std::type_index(typeid(int32)));
		check(HashFloat != HashInt32);

		struct F { float f; };
		uint32 HashF = std::GetTypeHash(std::type_index(typeid(F)));
		check(HashFloat != HashF);
	}

	{
		TUniquePtr<TTypeAgnosticArray<int32>> Array = MakeUnique<TTypeAgnosticArray<int32>>();
		ITypeAgnosticArray* Int = Array.Get();

		check(Array->Array.Num() == 0);
		Int->Add();
		check(Array->Array.Num() == 1);

		Int->Add();
		Int->Add();
		check(Array->Array.Num() == 3);

		Array->Array[0] = 1;
		Array->Array[2] = 2;
		Int->RemoveAt(1);
		check(Array->Array[0] == 1);
		check(Array->Array[1] == 2);

		TUniquePtr<ITypeAgnosticArray> NewArray = Int->NewArrayWithElement(1);
		TTypeAgnosticArray<int32>* NewArrayPtr = reinterpret_cast<TTypeAgnosticArray<int32>*>(NewArray.Get());
		if (ensure(NewArrayPtr))
		{
			check(NewArrayPtr->Array.Num() == 1);
			check(NewArrayPtr->Array[0] == 2);

			NewArrayPtr->CopyElement(Array.Get(), 1, 1);
			check(NewArrayPtr->Array.Num() == 2);
			check(NewArrayPtr->Array[0] == 2);
			check(NewArrayPtr->Array[1] == 2);
		}
	}

	{
		uint32 HashA = GetTypeHash(FEntity{ .Index = 0, .Version = 0 });
		uint32 HashB = GetTypeHash(FEntity{ .Index = 0, .Version = 1 });
		check(HashA != HashB);

		uint32 HashC = GetTypeHash(FEntity{ .Index = 1, .Version = 1 });
		check(HashA != HashC);
		check(HashB != HashC);
	}

	{
		FEntities Entities;
		check(Entities.EntityVersions.Num() == 0);
		check(Entities.EntityNotUsingStack.Num() == 0);

		FEntity E0 = Entities.New();
		check(E0.IsMaybeValid());
		check(Entities.IsValid(E0));
		check(Entities.EntityVersions.Num() == 1);
		check(Entities.EntityNotUsingStack.Num() == 0);

		FEntity E1 = Entities.New();
		check(E0 != E1);
		check(E1.IsMaybeValid());
		check(Entities.IsValid(E1));
		check(Entities.EntityVersions.Num() == 2);
		check(Entities.EntityNotUsingStack.Num() == 0);

		ensure(Entities.Destroy(E0));
		check(!Entities.IsValid(E0));
		check(Entities.EntityVersions.Num() == 2);
		check(Entities.EntityNotUsingStack.Num() == 1);

		ensure(!Entities.Destroy(E0));

		FEntity E2 = Entities.New();
		check(E0 != E2);
		check(E2.IsMaybeValid());
		check(Entities.IsValid(E2));
		check(Entities.EntityVersions.Num() == 2);
		check(Entities.EntityNotUsingStack.Num() == 0);
	}

	{
		TArray<std::type_index> Types
		{
			std::type_index(typeid(int32)),
			std::type_index(typeid(float)),
			std::type_index(typeid(bool)),
			std::type_index(typeid(int32)),
			std::type_index(typeid(float)),
			std::type_index(typeid(bool)),
			std::type_index(typeid(int32)),
			std::type_index(typeid(float)),
			std::type_index(typeid(bool)),
		};
		FArchetypes::CreateTypesSet(Types);

		for (int32 i = 1; i < Types.Num(); i++)
		{
			check(Types[i - 1] != Types[i]);
			check(Types[i - 1] < Types[i]);
		}
	}

	{
		struct FTag {};
		TArray<std::type_index> Types
		{
			std::type_index(typeid(int32)),
			std::type_index(typeid(float)),
			std::type_index(typeid(bool)),
			std::type_index(typeid(FTag)),
		};
		TMap<std::type_index, bool> IsTypeEmpty
		{
			{std::type_index(typeid(int32)),	std::is_empty<int32>()},
			{std::type_index(typeid(float)),	std::is_empty<float>()},
			{std::type_index(typeid(bool)),		std::is_empty<bool>()},
			{std::type_index(typeid(FTag)),		std::is_empty<FTag>()},
		};
		FArchetypes::CreateTypesSet(Types);
		FArchetype Arch0(Types);
		check(Arch0.Types.Num() == 4);

		FEntities Entities;
		FEntity E0 = Entities.New();
		FEntity E1 = Entities.New();
		FEntity E2 = Entities.New();

		check(Arch0.Entities.Num() == 0);
		ensure(Arch0.AddEntity(E0) == 0);
		ensure(Arch0.AddEntity(E1) == 1);
		ensure(Arch0.AddEntity(E2) == 2);
		check(Arch0.Entities.Num() == 3);

		ensure(Arch0.RemoveEntity(1, E1));
		check(Arch0.Entities.Num() == 3);

		check(nullptr == Arch0.TypeToComponents.FindByPredicate([](const TUniquePtr<ITypeAgnosticArray>& A) {return A.IsValid();}));
		Arch0.CreateComponentArrays<int32, float, bool>(3);

		int32 i = 0;
		for (const TUniquePtr<ITypeAgnosticArray>& Comps : Arch0.TypeToComponents)
		{
			if (IsTypeEmpty[Types[i]])
			{
				check(!Comps.IsValid());
			}
			else if (ensure(Comps.IsValid()))
			{
				
				TTypeAgnosticArray<int32>* ForceArray = reinterpret_cast<TTypeAgnosticArray<int32>*>(Comps.Get());
				if (ensure(ForceArray))
				{
					check(ForceArray->Array.Num() == 3);
				}
			}
			i++;
		}

		check(Arch0.GetComponentsOfType<int32>().IsSet());
		check(Arch0.GetComponentsOfType<float>().IsSet());
		check(Arch0.GetComponentsOfType<bool>().IsSet());
		check(!Arch0.GetComponentsOfType<FTag>().IsSet());

		check(!Arch0.GetComponentsOfType<double>().IsSet());

		check(Arch0.GetComponentsOfType<int32>().GetValue()->Num() == 3);
		check(Arch0.GetComponentsOfType<float>().GetValue()->Num() == 3);
		check(Arch0.GetComponentsOfType<bool>().GetValue()->Num() == 3);

		ensure(Arch0.SetComponentAtIndex<int32>(0, 0));
		ensure(Arch0.SetComponentAtIndex<int32>(1, 10));
		ensure(Arch0.SetComponentAtIndex<int32>(2, 20));

		{
			TArray<int32>& IntComps = *Arch0.GetComponentsOfType<int32>().GetValue();
			check(IntComps[0] == 0);
			check(IntComps[1] == 10);
			check(IntComps[2] == 20);
		}
	}

	check(!FArchetypeComponentIndex().IsMaybeValid());

	{
		TArray<std::type_index> TypesSet{
			std::type_index(typeid(int32)),
			std::type_index(typeid(float)),
			std::type_index(typeid(bool)),
			std::type_index(typeid(int32)),
			std::type_index(typeid(float)),
		};
		FArchetypes::CreateTypesSet(TypesSet);

		check(TypesSet.FilterByPredicate(
			[](std::type_index ti)
			{
				return ti == std::type_index(typeid(int32));
			}).Num() == 1);
		check(TypesSet.FilterByPredicate(
			[](std::type_index ti)
			{
				return ti == std::type_index(typeid(float));
			}).Num() == 1);
		check(TypesSet.FilterByPredicate(
			[](std::type_index ti)
			{
				return ti == std::type_index(typeid(bool));
			}).Num() == 1);
		check(!TypesSet.Contains(std::type_index(typeid(double))));

		{
			FArchetypes A;
			bool bIsNewA;

			TArray Types = { std::type_index(typeid(int32)),std::type_index(typeid(float)),std::type_index(typeid(float)) };
			int32 Index = A.GetArchetypeIndexNoComponents(Types, bIsNewA);

			check(bIsNewA);
			check(Types.FilterByPredicate(
				[](std::type_index ti)
				{
					return ti == std::type_index(typeid(int32));
				}).Num() == 1);
			check(Types.FilterByPredicate(
				[](std::type_index ti)
				{
					return ti == std::type_index(typeid(float));
				}).Num() == 1);

			int32 Index1 = A.GetArchetypeIndexNoComponents(Types, bIsNewA);
			check(!bIsNewA);
			check(Index == Index1);

			TArray Types2 = { std::type_index(typeid(int32)),std::type_index(typeid(float)),std::type_index(typeid(float)), std::type_index(typeid(double)) };
			int32 Index2 = A.GetArchetypeIndexNoComponents(Types2, bIsNewA);
			check(bIsNewA);
			check(Index != Index2);
		}

		{
			FArchetypes A;
			int32 Index0 = A.GetArchetypeIndex<int32, float>();
			int32 Index0Re = A.GetArchetypeIndex<int32, int32, float, float, float>();
			check(Index0 == Index0Re);

			int32 Index1 = A.GetArchetypeIndex<int32, float, double>();
			check(Index0 != Index1);
			int32 Index1Re = A.GetArchetypeIndex<int32, int32, float, float, float, double>();
			check(Index1 == Index1Re);

			FEntity E0{.Index = 69, .Version = 420};
			FEntity E0_Old{ .Index = 69, .Version = 20 };
			struct FInt { int x; };
			struct FFloat { float x; };
			struct FTag {};

			A.AddEntity(E0);
			check(!A.GetComponentOfEntityReadWrite<int>(E0).IsSet());
			check(!A.GetComponentOfEntityReadWrite<FInt>(E0).IsSet());
			ensure(A.RemoveEntity(E0_Old) == false);
			ensure(A.RemoveEntity(E0));

			A.AddEntity(E0, FInt{ 6000 }, FFloat{ 2000.f });
			check(A.GetComponentOfEntityReadWrite<FInt>(E0).GetValue()->x == 6000);
			check(A.GetComponentOfEntityReadWrite<FFloat>(E0).GetValue()->x == 2000.f);
			check(!A.GetComponentOfEntityReadWrite<int>(E0).IsSet());

			ensure(A.UpdateEntity(E0, TTemplatePack<FFloat>(), FTag(), FInt{7000}));
			check(!A.GetComponentOfEntityReadWrite<FFloat>(E0).IsSet());
			check(A.GetComponentOfEntityReadWrite<FTag>(E0).IsSet());
			check(A.GetComponentOfEntityReadWrite<FInt>(E0).GetValue()->x == 7000);

			ensure(!A.UpdateEntity(E0_Old, TTemplatePack<FTag>(), FFloat{}, FInt{ 1000 }));
			check(!A.GetComponentOfEntityReadWrite<FFloat>(E0).IsSet());
			check(A.GetComponentOfEntityReadWrite<FTag>(E0).IsSet());
			check(A.GetComponentOfEntityReadWrite<FInt>(E0).GetValue()->x == 7000);

			A.GetComponentOfEntityReadonly<FInt>(E0);
		}
	}

	UE_LOG(LogECS, Display, TEXT("UECSSubsystem::RunChecks Finished"));
	UE_DEBUG_BREAK();
}

/*
struct Xp
{
	uint32_t xp;
};

struct Health
{
	uint32_t current;
	uint32_t max;
};

void level_up(TQuery<Xp, Health, Health> query)
{
	vector<std::tuple<Xp, Health>> array;
	for (auto [xp, health, health2] : query)
	{
		printf("%p, %p\n", &xp, &health);
	}
}

int32 main(int32 argc, char* argv[])
{
	FArchetypes Archetypes;
	return 0;
}
*/

/*
fn main() {
	App::new()
		// Bevy itself:
		.add_plugins(DefaultPlugins)

		// Plugins from our game/project:
		.add_plugins(ui::MyUiPlugin)

		// events:
		.add_event::<LevelUpEvent>()

		// systems to run once at startup:
		.add_systems(Startup, spawn_things)

		// systems to run each frame:
		.add_systems(Update, (
			camera_follow_player,
			debug_levelups,
			debug_stats_change,
		))
		// ...

		// launch the app!
		.run();
}

#[derive(Component)]
struct Xp(u32);

#[derive(Component)]
struct Health {
	current: u32,
	max: u32,
}

fn level_up(
	// We want to access the Xp and Health data:
	mut query: Query<(&mut Xp, &mut Health)>,
) {
	// process all relevant entities
	for (mut xp, mut health) in query.iter_mut() {
		if xp.0 > 1000 {
			xp.0 -= 1000;
			health.max += 25;
			health.current = health.max;
		}
	}
}
*/

uint32 std::GetTypeHash(const std::type_index& Other)
{
	return Other.hash_code();
}

FEntity FEntities::New()
{
	if (EntityNotUsingStack.IsEmpty())
	{
		EntityVersions.Add(0);
		return { .Index = EntityVersions.Num() - 1, .Version = 0 };
	}
	int32 Reuse = EntityNotUsingStack.Pop();
	return { .Index = Reuse, .Version = EntityVersions[Reuse] };
}

uint32 GetTypeHash(const FEntity& Entity)
{
	return HashCombine(GetTypeHash(Entity.Index), Entity.Version);
}

bool FEntities::IsValid(const FEntity& Entity) const
{
	return EntityVersions.IsValidIndex(Entity.Index) && EntityVersions[Entity.Index] == Entity.Version;
}

bool FEntities::Destroy(const FEntity& Entity)
{
	if (IsValid(Entity))
	{
		++EntityVersions[Entity.Index];
		EntityNotUsingStack.Add(Entity.Index);
		return true;
	}
	return false;
}


FArchetype::FArchetype(const TArray<std::type_index>& InTypes) :
	Types(InTypes)
{
	// starts as null, okay
	TypeToComponents.SetNum(Types.Num());
}

FArchetype::FArchetype(TArray<std::type_index>&& InTypes) :
	Types(MoveTemp(InTypes))
{
	// starts as null, okay
	TypeToComponents.SetNum(Types.Num());
}

int32 FArchetype::AddEntity(const FEntity& Entity)
{
	if (ComponentIndicesNotUsingStack.IsEmpty())
	{
		Entities.Add(Entity);
		for (TUniquePtr<ITypeAgnosticArray>& Components : TypeToComponents)
		{
			if (ITypeAgnosticArray* Vector = Components.Get())
			{
				Vector->Add();
			}
		}
		return Entities.Num() - 1;
	}
	else
	{
		int32 ComponentIndex = ComponentIndicesNotUsingStack.Pop();
		check(!Entities[ComponentIndex].IsMaybeValid());
		Entities[ComponentIndex] = Entity;
		return ComponentIndex;
	}
}

bool FArchetype::RemoveEntity(int32 ComponentIndex, const FEntity& Entity)
{
	if (!Entities.IsValidIndex(ComponentIndex)) return false;
	if (Entities[ComponentIndex] != Entity) return false;

	check(Entities[ComponentIndex].IsMaybeValid());
	Entities[ComponentIndex] = FEntity();
	check(!ComponentIndicesNotUsingStack.Contains(ComponentIndex));
	ComponentIndicesNotUsingStack.Add(ComponentIndex);

	// Actual component data is left as is. No destructor called because unsafereturn true;
	// TODO could shrink components array
	return true;
}

void FArchetypes::CreateTypesSet(TArray<std::type_index>& Types)
{
	TArray<std::type_index> CheckCopy = Types;

	Types.StableSort();
	for (int32 i = 1; i < Types.Num(); i++)
	{
		if (Types[i - 1] == Types[i])
		{
			Types.RemoveAt(i);
			i--;
			continue;
		}
	}
}

int32 FArchetypes::GetArchetypeIndexNoComponents(TArray<std::type_index>& Types, bool& bIsNewArchetype)
{
	CreateTypesSet(Types);

	if (int32* ArchetypeIndexPtr = TypesToArchetypeIndex.Find(Types))
	{
		bIsNewArchetype = false;
		return *ArchetypeIndexPtr;
	}
	else
	{
		bIsNewArchetype = true;
		Archetypes.Add(FArchetype(Types));
		int32 ArchetypeIndex = Archetypes.Num() - 1;
		for (std::type_index Type : Types)
		{
			TypeToArchetypeIndices.FindOrAdd(Type).Add(ArchetypeIndex);
		}
		TypesToArchetypeIndex.Add(Types, ArchetypeIndex);
		return ArchetypeIndex;
	}
}

bool FArchetypes::RemoveEntity(const FEntity& Entity)
{
	if (!EntityToIndex.IsValidIndex(Entity.Index)) return false;
	FArchetypeComponentIndex& ArchetypeComponentIndex = EntityToIndex[Entity.Index];

	if (!Archetypes.IsValidIndex(ArchetypeComponentIndex.ArchetypeIndex)) return false;
	FArchetype& Archetype = Archetypes[ArchetypeComponentIndex.ArchetypeIndex];

	if (Archetype.RemoveEntity(ArchetypeComponentIndex.ComponentIndex, Entity))
	{
		check(ArchetypeComponentIndex.IsMaybeValid());
		ArchetypeComponentIndex = FArchetypeComponentIndex();
		return true;
	}
	return false;
}
