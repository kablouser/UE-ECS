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
		TUniquePtr<TTypeAgnosticArray<int>> Array = MakeUnique<TTypeAgnosticArray<int>>();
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
		TTypeAgnosticArray<int>* NewArrayPtr = reinterpret_cast<TTypeAgnosticArray<int>*>(NewArray.Get());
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
			std::type_index(typeid(int)),
			std::type_index(typeid(float)),
			std::type_index(typeid(bool)),
			std::type_index(typeid(int)),
			std::type_index(typeid(float)),
			std::type_index(typeid(bool)),
			std::type_index(typeid(int)),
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
			std::type_index(typeid(int)),
			std::type_index(typeid(float)),
			std::type_index(typeid(bool)),
			std::type_index(typeid(FTag)),
		};
		TMap<std::type_index, bool> IsTypeEmpty
		{
			{std::type_index(typeid(int)),		std::is_empty<int>()},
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

		FEntity R0, R1, R2;
		ensure(Arch0.RemoveEntity(1, &R1));
		check(R1 == E1);
		check(Arch0.Entities.Num() == 3);

		check(nullptr == Arch0.TypeToComponents.FindByPredicate([](const TUniquePtr<ITypeAgnosticArray>& A) {return A.IsValid();}));
		Arch0.CreateComponentArrays<int, float, bool>(3);

		int32 i = 0;
		for (const TUniquePtr<ITypeAgnosticArray>& Comps : Arch0.TypeToComponents)
		{
			if (IsTypeEmpty[Types[i]])
			{
				check(!Comps.IsValid());
			}
			else if (ensure(Comps.IsValid()))
			{
				
				TTypeAgnosticArray<int>* ForceArray = reinterpret_cast<TTypeAgnosticArray<int>*>(Comps.Get());
				if (ensure(ForceArray))
				{
					check(ForceArray->Array.Num() == 3);
				}
			}
			i++;
		}

		check(Arch0.GetComponentsOfType<int>().IsSet());
		check(Arch0.GetComponentsOfType<float>().IsSet());
		check(Arch0.GetComponentsOfType<bool>().IsSet());
		check(!Arch0.GetComponentsOfType<FTag>().IsSet());

		check(!Arch0.GetComponentsOfType<double>().IsSet());

		check(Arch0.GetComponentsOfType<int>().GetValue()->Num() == 3);
		check(Arch0.GetComponentsOfType<float>().GetValue()->Num() == 3);
		check(Arch0.GetComponentsOfType<bool>().GetValue()->Num() == 3);

		ensure(SetComponentAtIndex<int>(0, 0));
		ensure(SetComponentAtIndex<int>(1, 1));
		ensure(SetComponentAtIndex<int>(2, 2));



	}

	check(!FArchetypeComponentIndex().IsMaybeValid());

	UE_LOG(LogECS, Display, TEXT("UECSSubsystem::RunChecks Finished"));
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

int main(int argc, char* argv[])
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

bool FArchetype::RemoveEntity(int32 ComponentIndex, FEntity* OutRemovedEntity)
{
	if (!Entities.IsValidIndex(ComponentIndex)) return false;

	if (OutRemovedEntity != nullptr)
	{
		*OutRemovedEntity = Entities[ComponentIndex];
	}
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
	FArchetypeComponentIndex ArchetypeComponentIndex = EntityToIndex[Entity.Index];
	check(ArchetypeComponentIndex.IsMaybeValid());
	EntityToIndex[Entity.Index] = FArchetypeComponentIndex();

	if (!Archetypes.IsValidIndex(ArchetypeComponentIndex.ArchetypeIndex)) return false;
	FArchetype& Archetype = Archetypes[ArchetypeComponentIndex.ArchetypeIndex];

	FEntity RemovedEntity;
	if (ensure(Archetype.RemoveEntity(ArchetypeComponentIndex.ComponentIndex, &RemovedEntity)))
	{
		check(RemovedEntity == Entity);
		return true;
	}
	return false;
}
