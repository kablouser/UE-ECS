// Copyright Epic Games, Inc. All Rights Reserved.

#include "ECS.h"
#include <mutex>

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

//template<typename T, int32... Indices>
//auto Bar(T* tuplePtr, std::index_sequence<Indices...>)
//{
//	return std::make_tuple(tuplePtr->Get<Indices>()...);
//}
//
//template<typename ...Ts>
///*TTuple<FEntity, Ts*...>*/void Foo()
//{
//	/*return MakeTuple(
//		FEntity(),
//		Input[TMakeIntegerSequence<int32, sizeof...(Ts)>...][Index]
//	);*/
//	TTuple<Ts...> vals;
//	auto t = Bar(&vals, std::make_index_sequence<sizeof...(Ts)>{});
//	int breakI = 56;
//}

void UECSSubsystem::RunChecks()
{
	using namespace ECS;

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

		FEntity E0 = Entities.NewInternal();
		check(E0.IsMaybeValid());
		check(Entities.IsValid(E0));
		check(Entities.EntityVersions.Num() == 1);
		check(Entities.EntityNotUsingStack.Num() == 0);

		FEntity E1 = Entities.NewInternal();
		check(E0 != E1);
		check(E1.IsMaybeValid());
		check(Entities.IsValid(E1));
		check(Entities.EntityVersions.Num() == 2);
		check(Entities.EntityNotUsingStack.Num() == 0);

		ensure(Entities.DestroyInternal(E0));
		check(!Entities.IsValid(E0));
		check(Entities.EntityVersions.Num() == 2);
		check(Entities.EntityNotUsingStack.Num() == 1);

		ensure(!Entities.DestroyInternal(E0));

		FEntity E2 = Entities.NewInternal();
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
		FEntity E0 = Entities.NewInternal();
		FEntity E1 = Entities.NewInternal();
		FEntity E2 = Entities.NewInternal();

		check(Arch0.Entities.Num() == 0);
		ensure(Arch0.NewEntity(E0) == 0);
		ensure(Arch0.NewEntity(E1) == 1);
		ensure(Arch0.NewEntity(E2) == 2);
		check(Arch0.Entities.Num() == 3);

		ensure(Arch0.DestroyEntity(1, E1));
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

		struct FInt { int x; };
		struct FFloat { float x; };
		struct FTag {};
		{
			FArchetypes A;
			int32 Index0 = A.GetArchetypeIndex<int32, float>();
			int32 Index0Re = A.GetArchetypeIndex<int32, int32, float, float, float>();
			check(Index0 == Index0Re);

			int32 Index1 = A.GetArchetypeIndex<int32, float, double>();
			check(Index0 != Index1);
			int32 Index1Re = A.GetArchetypeIndex<int32, int32, float, float, float, double>();
			check(Index1 == Index1Re);

			FEntity E0{ .Index = 69, .Version = 420 };

			A.NewEntityInternal(E0);
			check(!A.GetComponentOfEntityReadWrite<int>(E0).IsSet());
			check(!A.GetComponentOfEntityReadWrite<FInt>(E0).IsSet());
			ensure(A.DestroyEntityInternal(E0));

			A.NewEntityInternal(E0, FInt{ 6000 }, FFloat{ 2000.f });
			check(A.GetComponentOfEntityReadWrite<FInt>(E0).GetValue()->x == 6000);
			check(A.GetComponentOfEntityReadWrite<FFloat>(E0).GetValue()->x == 2000.f);
			check(!A.GetComponentOfEntityReadWrite<int>(E0).IsSet());

			ensure(A.UpdateEntity(E0, TParameterPack<FFloat>(), FTag(), FInt{ 7000 }));
			check(!A.GetComponentOfEntityReadWrite<FFloat>(E0).IsSet());
			// tags cannot be got, because no data exists
			check(!A.GetComponentOfEntityReadWrite<FTag>(E0).IsSet());
			check(A.GetComponentOfEntityReadWrite<FInt>(E0).GetValue()->x == 7000);

			check(!A.GetComponentOfEntityReadWrite<FFloat>(E0).IsSet());
			// tags cannot be got, because no data exists
			check(!A.GetComponentOfEntityReadWrite<FTag>(E0).IsSet());
			check(A.GetComponentOfEntityReadWrite<FInt>(E0).GetValue()->x == 7000);

			A.GetComponentOfEntityReadOnly<FInt>(E0);
		}

		{
			FArchetypes A;

			FEntity EInt{ .Index = 0, .Version = 4 };
			FEntity EIntFloat{ .Index = 1, .Version = 5 };
			FEntity EIntFloatTag{ .Index = 2, .Version = 6 };
			A.NewEntityInternal(EInt, FInt{ 0 });
			A.NewEntityInternal(EIntFloat, FInt{ 10 }, FFloat{ 10.f });
			A.NewEntityInternal(EIntFloatTag, FInt{ 20 }, FFloat{ 20.f }, FTag{});

			auto FindFInt = A.GetComponentsOfTypes<FInt>();
			int Matches[3] = { 0 };
			for (auto EntityAndComponents : FindFInt)
			{
				if (EntityAndComponents.Get<0>() == EInt)
				{
					++Matches[0];
					check(EntityAndComponents.Get<1>().Value->x == 0);
				}
				else if (EntityAndComponents.Get<0>() == EIntFloat)
				{
					++Matches[1];
					check(EntityAndComponents.Get<1>().Value->x == 10);
				}
				else if (EntityAndComponents.Get<0>() == EIntFloatTag)
				{
					++Matches[2];
					check(EntityAndComponents.Get<1>().Value->x == 20);
				}
				else
				{
					checkNoEntry();
				}
			}
			check(Matches[0] == 1);
			check(Matches[1] == 1);
			check(Matches[2] == 1);

			Matches[0] = Matches[1] = Matches[2] = 0;
			auto FindFIntFFloat = A.GetComponentsOfTypes<FInt, FFloat>();
			for (auto EntityAndComponents : FindFIntFFloat)
			{
				if (EntityAndComponents.Get<0>() == EIntFloat)
				{
					++Matches[1];
					check(EntityAndComponents.Get<1>().Get<0>()->x == 10);
					check(EntityAndComponents.Get<1>().Get<1>()->x == 10.f);
				}
				else if (EntityAndComponents.Get<0>() == EIntFloatTag)
				{
					++Matches[2];
					check(EntityAndComponents.Get<1>().Get<0>()->x == 20);
					check(EntityAndComponents.Get<1>().Get<1>()->x == 20.f);
				}
				else
				{
					checkNoEntry();
				}
			}
			check(Matches[1] == 1);
			check(Matches[2] == 1);

			Matches[0] = Matches[1] = Matches[2] = 0;
			auto FindFIntFFloatFTag = A.GetComponentsOfTypes<FInt, FFloat, FTag>();
			for (auto EntityAndComponents : FindFIntFFloatFTag)
			{
				if (EntityAndComponents.Get<0>() == EIntFloatTag)
				{
					++Matches[2];
					check(EntityAndComponents.Get<1>().Get<0>()->x == 20);
					check(EntityAndComponents.Get<1>().Get<1>()->x == 20.f);
				}
				else
				{
					checkNoEntry();
				}
			}
			check(Matches[2] == 1);

			Matches[0] = Matches[1] = Matches[2] = 0;
			auto FindFTag = A.GetComponentsOfTypes<FTag>();
			for (auto EntityAndComponents : FindFTag)
			{
				if (EntityAndComponents.Get<0>() == EIntFloatTag)
				{
					++Matches[2];
				}
				else
				{
					checkNoEntry();
				}
			}
			check(Matches[2] == 1);
		}
	}

	{
		struct FInt { int x; };
		struct FFloat { float x; };
		struct FTag {};

		struct TestSystemEntities
		{
			static void System1(TQuery<FInt> Query)
			{
				SCOPED_NAMED_EVENT(System1, FColor::White);
				int32 Match[4]{ 0 };
				for (auto [Entity, Comps] : Query)
				{
					switch (Entity.Index)
					{
					default:
						checkNoEntry();
						break;
					case 1:
						++Match[1];
						break;
					case 2:
						++Match[2];
						break;
					case 3:
						++Match[3];
						break;
					}
				}
				check(Match[1] == 1);
				check(Match[2] == 1);
				check(Match[3] == 1);
			}

			static void System2(TQuery<FInt, FFloat> Query)
			{
				SCOPED_NAMED_EVENT(System2, FColor::White);
				int32 Match[4]{ 0 };
				for (auto [Entity, Comps] : Query)
				{
					switch (Entity.Index)
					{
					default:
						checkNoEntry();
						break;
					case 2:
						++Match[2];
						break;
					case 3:
						++Match[3];
						break;
					}
				}
				check(Match[2] == 1);
				check(Match[3] == 1);
			}

			static void System3(TQuery<const FInt, FFloat>::Without<FTag> Query)
			{
				SCOPED_NAMED_EVENT(System3, FColor::White);
				int32 Match[4]{ 0 };
				for (auto [Entity, Comps] : Query)
				{
					switch (Entity.Index)
					{
					default:
						checkNoEntry();
						break;
					case 2:
						++Match[2];
						break;
					}
				}
				check(Match[2] == 1);
			}
		};

		{
			FRunner Runner;
			FEntity E0 = Runner.NewEntityWithComps();
			FEntity E1 = Runner.NewEntityWithComps(FInt{ 1 });
			FEntity E2 = Runner.NewEntityWithComps(FInt{ 2 }, FFloat{ 2.f });
			FEntity E3 = Runner.NewEntityWithComps(FInt{ 3 }, FFloat{ 3.f }, FTag{});

			Runner
				.AddSystem(EScheduleLabel::Startup, TestSystemEntities::System1)
				.AddSystem(EScheduleLabel::Startup, TestSystemEntities::System2)
				.AddSystem(EScheduleLabel::Startup, TestSystemEntities::System3);

			check(Runner.Systems[(int32)EScheduleLabel::Startup][0]->WriteOnlyTypes.Contains(std::type_index(typeid(FInt))));
			check(!Runner.Systems[(int32)EScheduleLabel::Startup][0]->ReadOnlyTypes.Contains(std::type_index(typeid(FInt))));

			check(Runner.Systems[(int32)EScheduleLabel::Startup][1]->WriteOnlyTypes.Contains(std::type_index(typeid(FInt))));
			check(!Runner.Systems[(int32)EScheduleLabel::Startup][1]->ReadOnlyTypes.Contains(std::type_index(typeid(FInt))));
			check(Runner.Systems[(int32)EScheduleLabel::Startup][1]->WriteOnlyTypes.Contains(std::type_index(typeid(FFloat))));
			check(!Runner.Systems[(int32)EScheduleLabel::Startup][1]->ReadOnlyTypes.Contains(std::type_index(typeid(FFloat))));

			check(!Runner.Systems[(int32)EScheduleLabel::Startup][2]->WriteOnlyTypes.Contains(std::type_index(typeid(FInt))));
			check(Runner.Systems[(int32)EScheduleLabel::Startup][2]->ReadOnlyTypes.Contains(std::type_index(typeid(FInt))));
			check(Runner.Systems[(int32)EScheduleLabel::Startup][2]->WriteOnlyTypes.Contains(std::type_index(typeid(FFloat))));
			check(!Runner.Systems[(int32)EScheduleLabel::Startup][2]->ReadOnlyTypes.Contains(std::type_index(typeid(FFloat))));

			Runner.Run();
		}

		struct TestSystemRW
		{
			static void SystemConstInt(TQuery<const FInt> Query)
			{
				SCOPED_NAMED_EVENT(SystemConstInt, FColor::White);
				for (auto [Entity, Comps] : Query)
				{
					check(Comps.Get<0>()->x == 0);
				}

				FPlatformProcess::Sleep(1.f);
			}

			static void SystemConstFloat(TQuery<const FFloat> Query)
			{
				SCOPED_NAMED_EVENT(SystemConstFloat, FColor::White);
				for (auto [Entity, Comps] : Query)
				{
					check(Comps.Get<0>()->x == 0);
				}

				FPlatformProcess::Sleep(1.f);
			}

			static void SystemConstIntWFloat(TQuery<const FInt, FFloat> Query)
			{
				SCOPED_NAMED_EVENT(SystemConstIntWFloat, FColor::White);
				for (auto [Entity, Comps] : Query)
				{
					check(Comps.Get<0>()->x == 0);
					check(Comps.Get<1>()->x == 0.0f);
					Comps.Get<1>()->x = 1.0f;
				}

				FPlatformProcess::Sleep(1.f);

				for (auto [Entity, Comps] : Query)
				{
					Comps.Get<1>()->x = 0.0f;
				}
			}

			static void SystemWIntConstFloat(TQuery<FInt, const FFloat> Query)
			{
				SCOPED_NAMED_EVENT(SystemWIntConstFloat, FColor::White);
				for (auto [Entity, Comps] : Query)
				{
					check(Comps.Get<0>()->x == 0);
					check(Comps.Get<1>()->x == 0.0f);
					Comps.Get<0>()->x = 1;
				}

				FPlatformProcess::Sleep(1.f);

				for (auto [Entity, Comps] : Query)
				{
					Comps.Get<0>()->x = 0;
				}
			}

			static void SystemWIntWFloat(TQuery<FInt, FFloat> Query)
			{
				SCOPED_NAMED_EVENT(SystemWIntWFloat, FColor::White);
				for (auto [Entity, Comps] : Query)
				{
					check(Comps.Get<0>()->x == 0);
					check(Comps.Get<1>()->x == 0.0f);
					Comps.Get<0>()->x = 1;
					Comps.Get<1>()->x = 1.f;
				}

				FPlatformProcess::Sleep(1.f);

				for (auto [Entity, Comps] : Query)
				{
					Comps.Get<0>()->x = 0;
					Comps.Get<1>()->x = 0.f;
				}
			}
		};

		{
			FRunner Runner;
			Runner.NewEntityWithComps();
			Runner.NewEntityWithComps();
			Runner.NewEntityWithComps(FInt{ 0 });
			Runner.NewEntityWithComps(FInt{ 0 });
			Runner.NewEntityWithComps(FInt{ 0 });
			Runner.NewEntityWithComps(FFloat{ 0 });
			Runner.NewEntityWithComps(FFloat{ 0 });
			Runner.NewEntityWithComps(FFloat{ 0 });
			Runner.NewEntityWithComps(FInt{ 0 }, FFloat{ 0.f });
			Runner.NewEntityWithComps(FInt{ 0 }, FFloat{ 0.f });
			Runner.NewEntityWithComps(FInt{ 0 }, FFloat{ 0.f });

			TRACE_BOOKMARK(TEXT("Parallel Test"));
			SCOPED_NAMED_EVENT(Parallel_Test, FColor::White);
			Runner
				.AddSystem(EScheduleLabel::Startup, TestSystemRW::SystemConstInt)
				.AddSystem(EScheduleLabel::Startup, TestSystemRW::SystemConstFloat)
				.AddSystem(EScheduleLabel::Startup, TestSystemRW::SystemConstIntWFloat)
				.AddSystem(EScheduleLabel::Startup, TestSystemRW::SystemWIntConstFloat)
				.AddSystem(EScheduleLabel::Startup, TestSystemRW::SystemWIntWFloat);
			Runner.Run();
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

namespace ECS
{
	FEntity FEntities::NewInternal()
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
		return HashCombine(::GetTypeHash(Entity.Index), Entity.Version);
	}

	bool FEntities::IsValid(const FEntity& Entity) const
	{
		return EntityVersions.IsValidIndex(Entity.Index) && EntityVersions[Entity.Index] == Entity.Version;
	}

	bool FEntities::DestroyInternal(const FEntity& Entity)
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

	int32 FArchetype::NewEntity(const FEntity& Entity)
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

	bool FArchetype::DestroyEntity(int32 ComponentIndex, const FEntity& Entity)
	{
		if (!Entities.IsValidIndex(ComponentIndex)) return false;
		// dont check version because we are relaxed
		if (Entities[ComponentIndex].Index != Entity.Index) return false;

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

	bool FArchetypes::DestroyEntityInternal(const FEntity& Entity)
	{
		if (!EntityToIndex.IsValidIndex(Entity.Index)) return false;
		FArchetypeComponentIndex& ArchetypeComponentIndex = EntityToIndex[Entity.Index];

		if (!Archetypes.IsValidIndex(ArchetypeComponentIndex.ArchetypeIndex)) return false;
		FArchetype& Archetype = Archetypes[ArchetypeComponentIndex.ArchetypeIndex];

		if (Archetype.DestroyEntity(ArchetypeComponentIndex.ComponentIndex, Entity))
		{
			check(ArchetypeComponentIndex.IsMaybeValid());
			ArchetypeComponentIndex = FArchetypeComponentIndex();
			return true;
		}
		return false;
	}

	FRunner& FRunner::Run()
	{
		struct FParallelWork
		{
			TSet<std::type_index> WriteOnlyTypes;
			TSet<std::type_index> ReadOnlyTypes;
			TArray<ISystem*> Systems;
		};

		for (TArray<TUniquePtr<ISystem>>& Schedule : Systems)
		{
			TArray<FParallelWork> ParallelWorks;

			for (TUniquePtr<ISystem>& System : Schedule)
			{
				FParallelWork* AddParallelWork = nullptr;
				for (FParallelWork& ParallelWork : ParallelWorks)
				{
					bool bCanParallel = true;
					for (std::type_index Type : System->WriteOnlyTypes)
					{
						if (ParallelWork.WriteOnlyTypes.Contains(Type) ||
							ParallelWork.ReadOnlyTypes.Contains(Type))
						{
							bCanParallel = false;
							break;
						}
					}
					if (!bCanParallel) continue;

					AddParallelWork = &ParallelWork;
					break;
				}

				if (AddParallelWork == nullptr)
				{
					AddParallelWork = &ParallelWorks.AddDefaulted_GetRef();
				}
				AddParallelWork->WriteOnlyTypes.Append(System->WriteOnlyTypes);
				AddParallelWork->ReadOnlyTypes.Append(System->ReadOnlyTypes);
				AddParallelWork->Systems.Add(System.Get());
			}

			for (FParallelWork& ParallelWork : ParallelWorks)
			{
				ParallelFor(ParallelWork.Systems.Num(),
					[this, ParallelWork](int i) {
						ParallelWork.Systems[i]->Run(*this);
					},
					EParallelForFlags::Unbalanced);
			}
		}

		return *this;
	}

	FEntity FRunner::NewEntity()
	{
		FEntity Result = Entities.NewInternal();
		Archetypes.NewEntityInternal(Result);
		return Result;
	}

	bool FRunner::DestroyEntity(const FEntity& Entity)
	{
		bool Res0 = Entities.DestroyInternal(Entity);
		bool Res1 = Archetypes.DestroyEntityInternal(Entity);
		check(Res0 == Res1);
		return Res0 && Res1;
	}
}
