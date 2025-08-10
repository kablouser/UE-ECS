// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "Modules/ModuleManager.h"
#include "Misc/Optional.h"
//#include "Platform.h"
#include <typeindex>
#include "ECS.generated.h"

//UE_DISABLE_OPTIMIZATION

class FECSModule : public IModuleInterface
{
};

namespace std
{
	uint32 GetTypeHash(const std::type_index& Other);
}

// convience for template programming
template <typename... Ts>
struct TTemplatePack {};

struct ITypeAgnosticArray
{
	virtual ~ITypeAgnosticArray() {}
	virtual void Add() = 0;
	virtual void RemoveAt(int32 Index) = 0;
	// New array of the same type with one elemnent at Index
	virtual TUniquePtr<ITypeAgnosticArray> NewArrayWithElement(int32 Index) = 0;
	// Copy element from other array if the type is the same
	virtual void CopyElement(ITypeAgnosticArray* FromArray, int32 FromIndex, int32 IntoIndex) = 0;
};

template<typename T>
struct TTypeAgnosticArray : ITypeAgnosticArray
{
	TArray<T> Array;

	TTypeAgnosticArray(int32 Num = 0) { Array.SetNum(Num); }
	~TTypeAgnosticArray() override {}
	void Add() override
	{
		Array.AddDefaulted();
	}
	void RemoveAt(int32 Index) override
	{
		Array.RemoveAt(Index);
	}
	TUniquePtr<ITypeAgnosticArray> NewArrayWithElement(int32 Index)
	{
		TUniquePtr<TTypeAgnosticArray<T>> Result = MakeUnique<TTypeAgnosticArray<T>>();
		Result->Array.Add(Array[Index]);
		return Result;
	}
	void CopyElement(ITypeAgnosticArray* FromArray, int32 FromIndex, int32 IntoIndex)
	{
		if (IntoIndex < 0)
		{
			checkNoEntry();
			return;
		}

		TTypeAgnosticArray<T>* CastFrom = reinterpret_cast<TTypeAgnosticArray<T>*>(FromArray);
		if (CastFrom != nullptr)
		{
			if (!Array.IsValidIndex(IntoIndex))
			{
				Array.SetNum(IntoIndex + 1);
			}
			Array[IntoIndex] = CastFrom->Array[FromIndex];
		}
	}
};

struct FEntity
{
	int32 Index = -1;
	int32 Version = -1;

	bool operator==(const FEntity&) const = default;
	bool IsMaybeValid() const { return 0 <= Index && 0 <= Version; }
};

uint32 GetTypeHash(const FEntity& Entity);

struct FEntities
{
	// length = entities
	TArray<int32> EntityVersions;
	// entity indices which are free
	TArray<int32> EntityNotUsingStack;

	FEntity New();
	bool IsValid(const FEntity& Entity) const;
	bool Destroy(const FEntity& Entity);
};

struct FArchetype
{
	// must be unique and sorted
	TArray<std::type_index> Types;
	// might be null. vector of components foreach type
	TArray<TUniquePtr<ITypeAgnosticArray>> TypeToComponents;
	// might be invalid. entities foreach component
	TArray<FEntity> Entities;
	TArray<int32> ComponentIndicesNotUsingStack;

	FArchetype(const TArray<std::type_index>& InTypes);
	FArchetype(TArray<std::type_index>&& InTypes);

	// returns ComponentIndex where Entity was allocated
	int32 AddEntity(const FEntity& Entity);
	bool RemoveEntity(int32 ComponentIndex, const FEntity& Entity);

	template<typename ...Ts>
	void CreateComponentArrays(int32 ArrayNum)
	{
		([&]
		{
			if (std::is_empty_v<Ts>)
				return;

			int32 TypeIndex = Algo::BinarySearch(Types, std::type_index(typeid(Ts)));
			if (TypeIndex != INDEX_NONE && TypeToComponents[TypeIndex] == nullptr)
			{
				TypeToComponents[TypeIndex] = MakeUnique<TTypeAgnosticArray<Ts>>(ArrayNum);
			}
		} (), ...);
	}

	template<typename T>
	TOptional<TArray<T>*> GetComponentsOfType()
	{
		if (std::is_empty_v<T>)
			return {};

		int32 TypeIndex = Algo::BinarySearch(Types, std::type_index(typeid(T)));
		if (TypeIndex != INDEX_NONE)
		{
			TTypeAgnosticArray<T>* Components = reinterpret_cast<TTypeAgnosticArray<T>*>(TypeToComponents[TypeIndex].Get());
			if (ensure(Components != nullptr))
				return &Components->Array;
		}

		return {};
	}

	template<typename T>
	bool SetComponentAtIndex(int32 Index, T&& Component)
	{
		TOptional<TArray<T>*> OptionalComponents = GetComponentsOfType<T>();
		if (OptionalComponents.IsSet())
		{
			(*OptionalComponents.GetValue())[Index] = MoveTemp(Component);
			return true;
		}
		return false;
	}
};

struct FArchetypeComponentIndex
{
	int32 ArchetypeIndex = -1;
	int32 ComponentIndex = -1;
	bool IsMaybeValid() const { return 0 <= ArchetypeIndex && 0 <= ComponentIndex; }
};

struct FArchetypes
{
	TArray<FArchetype> Archetypes;
	// Set of types maps to an archetype
	// Arrays must be unique and sorted
	TMap<TArray<std::type_index>, int32> TypesToArchetypeIndex;
	// a type maps to every archetype which contains it
	TMap<std::type_index, TArray<int32>> TypeToArchetypeIndices;
	// one to one mapping to entities
	TArray<FArchetypeComponentIndex> EntityToIndex;

	// DONE
	static void CreateTypesSet(TArray<std::type_index>& Types);

	// DONE
	// component arrays are not initialised
	int32 GetArchetypeIndexNoComponents(TArray<std::type_index>& Types, bool& bIsNewArchetype);

	// DONE
	template<typename ...Ts>
	int32 GetArchetypeIndex()
	{
		bool bIsNewArchetype = false;
		TArray<std::type_index> Types{std::type_index(typeid(Ts))...};
		int32 Result = GetArchetypeIndexNoComponents(Types, bIsNewArchetype);
		if (bIsNewArchetype)
		{
			Archetypes[Result].CreateComponentArrays<Ts...>(0);
		}
		return Result;
	}

	// DONE
	template<typename ...Ts>
	void AddEntity(const FEntity& Entity, Ts&&... Components)
	{
		int32 ArchetypeIndex = GetArchetypeIndex<Ts...>();
		int32 ComponentIndex;
		FArchetype& Archetype = Archetypes[ArchetypeIndex];
		if (Archetype.ComponentIndicesNotUsingStack.IsEmpty())
		{
			Archetype.Entities.Add(Entity);
			ComponentIndex = Archetype.Entities.Num() - 1;
			for (TUniquePtr<ITypeAgnosticArray>& ArchetypeComponents : Archetype.TypeToComponents)
			{
				if (ITypeAgnosticArray* Vector = ArchetypeComponents.Get())
				{
					Vector->Add();
				}
			}
		}
		else
		{
			ComponentIndex = Archetype.ComponentIndicesNotUsingStack.Pop();
			check(!Archetype.Entities[ComponentIndex].IsMaybeValid());
			Archetype.Entities[ComponentIndex] = Entity;
		}

		if (!EntityToIndex.IsValidIndex(Entity.Index))
		{
			EntityToIndex.SetNum(Entity.Index + 1);
		}
		EntityToIndex[Entity.Index] = FArchetypeComponentIndex{
			.ArchetypeIndex = ArchetypeIndex,
			.ComponentIndex = ComponentIndex
		};

		(Archetype.SetComponentAtIndex(ComponentIndex, MoveTemp(Components)), ...);
	}

	// DONE
	bool RemoveEntity(const FEntity& Entity);

	// DONE
	// Not for updating component data.
	// Updates entity archetype given types removed and added. Changes archetype once if indeed types have changed.
	// RemoveTypes is applied first then AddTypes.
	//
	// Example:
	template<
		typename... RemoveTypes,
		typename... AddTypes>
	bool UpdateEntity(
		const FEntity& Entity,
		TTemplatePack<RemoveTypes...>,
		AddTypes&&... AddComponents)
	{
		if (!EntityToIndex.IsValidIndex(Entity.Index)) return false;
		FArchetypeComponentIndex* ArchetypeComponentIndex = &EntityToIndex[Entity.Index];
		check(ArchetypeComponentIndex->IsMaybeValid());

		if (!Archetypes.IsValidIndex(ArchetypeComponentIndex->ArchetypeIndex)) return false;
		FArchetype& OldArchetype = Archetypes[ArchetypeComponentIndex->ArchetypeIndex];
		TArray<std::type_index> ChangeTypes = OldArchetype.Types;

		([&]
			{
				ChangeTypes.RemoveSingle(std::type_index(typeid(RemoveTypes)));
			} (), ...);

		([&]
			{
				ChangeTypes.Add(std::type_index(typeid(AddTypes)));
			} (), ...);

		CreateTypesSet(ChangeTypes);
		bool bTypesChanged = false;
		if (OldArchetype.Types != ChangeTypes)
		{
			bTypesChanged = true;
			// archetype actually changed

			bool bIsNewArchetype;
			int32 NewArchetypeIndex = GetArchetypeIndexNoComponents(ChangeTypes, bIsNewArchetype);

			FArchetype& NewArchetype = Archetypes[NewArchetypeIndex];
			FArchetypeComponentIndex NewArchetypeComponentIndex{
				.ArchetypeIndex = NewArchetypeIndex,
			};
			if (bIsNewArchetype)
			{
				// new array only has this entity
				NewArchetypeComponentIndex.ComponentIndex = 0;
				// copy old component arrays using types
				for (int32 NewTypeIndex = 0; NewTypeIndex < ChangeTypes.Num(); ++NewTypeIndex)
				{
					const std::type_index& NewType = ChangeTypes[NewTypeIndex];
					int32 OldTypeIndex = Algo::BinarySearch(OldArchetype.Types, NewType);
					if (OldTypeIndex != INDEX_NONE)
					{
						NewArchetype.TypeToComponents[NewTypeIndex] =
							OldArchetype.TypeToComponents[OldTypeIndex]->NewArrayWithElement(ArchetypeComponentIndex->ComponentIndex);
					}
				}
				// new typed components
				NewArchetype.CreateComponentArrays<AddTypes...>(1);
			}
			else
			{
				// find suitable ComponentIndex
				NewArchetypeComponentIndex.ComponentIndex = NewArchetype.AddEntity(Entity);

				// copy old component arrays using types
				for (int32 NewTypeIndex = 0; NewTypeIndex < ChangeTypes.Num(); ++NewTypeIndex)
				{
					const std::type_index& NewType = ChangeTypes[NewTypeIndex];
					int32 OldTypeIndex = Algo::BinarySearch(OldArchetype.Types, NewType);
					if (OldTypeIndex != INDEX_NONE)
					{
						NewArchetype.TypeToComponents[NewTypeIndex]->CopyElement(
							OldArchetype.TypeToComponents[OldTypeIndex].Get(),
							ArchetypeComponentIndex->ComponentIndex,
							NewArchetypeComponentIndex.ComponentIndex);
					}
				}
			}

			ensure(OldArchetype.RemoveEntity(ArchetypeComponentIndex->ComponentIndex, Entity));
			*ArchetypeComponentIndex = NewArchetypeComponentIndex;
		}

		// move in new components
		(Archetypes[ArchetypeComponentIndex->ArchetypeIndex].SetComponentAtIndex(
			ArchetypeComponentIndex->ComponentIndex, MoveTemp(AddComponents)), ...);
		return bTypesChanged;
	}

	// DONE
	template<typename T>
	TOptional<T*> GetComponentOfEntityReadWrite(const FEntity& Entity)
	{
		if (!EntityToIndex.IsValidIndex(Entity.Index)) return {};
		FArchetypeComponentIndex& ArchetypeComponentIndex = EntityToIndex[Entity.Index];
		check(ArchetypeComponentIndex.IsMaybeValid());

		if (!ensure(Archetypes.IsValidIndex(ArchetypeComponentIndex.ArchetypeIndex))) return {};
		FArchetype& Archetype = Archetypes[ArchetypeComponentIndex.ArchetypeIndex];

		check(
			Archetype.Entities.IsValidIndex(ArchetypeComponentIndex.ComponentIndex) &&
			Archetype.Entities[ArchetypeComponentIndex.ComponentIndex] == Entity);

		TOptional<TArray<T>*> OptionalComponents = Archetype.GetComponentsOfType<T>();
		if (!ensure(OptionalComponents.IsSet() && OptionalComponents.GetValue() != nullptr)) return {};

		TArray<T>& Components = *OptionalComponents.GetValue();
		if (!ensure(Components.IsValidIndex(ArchetypeComponentIndex.ComponentIndex))) return {};

		return &Components[ArchetypeComponentIndex.ComponentIndex];
	}

	template<typename T>
	TOptional<const T*> GetComponentOfEntityReadonly(const FEntity& Entity)
	{
		return TOptional<const T*>(GetComponentOfEntityReadWrite<T>(Entity).Get(nullptr));
	}

	/*
	// returns ({entities matching type ...}, {{components by archetype} ...})
	// num of entities = sum of all components
	template<typename T>
	tuple<vector<FEntity>, vector<const vector<T>*>> GetComponentsOfType();

	template<typename ...Ts>
	tuple<tuple<vector<FEntity>, vector<const vector<Ts>*>>...> GetComponentsOfTypes()
	{
		return make_tuple(
			GetComponentsOfType<Ts>()...
		);
	}

	template<typename T>
	optional<vector<T>&> GetComponentsOfType()
	{
		if (std::is_empty_v<T>)
			return {};

		auto Iterator = find(TypeidHashcodes.begin(), TypeidHashcodes.end(), typeid(T).hash_code());
		if (Iterator == TypeidHashcodes.end())
		{
			return {};
		}
		std::size_t Index = distance(TypeidHashcodes.begin(), Iterator);

		IVector* Components = TypeToComponents[Index].get();
		if (Components == nullptr)
		{
			Components = TypeToComponents[Index] = make_unique<TVector<T>>();
		}
		return reinterpret_cast<TVector<T>*>(Components)->vector;
	}*/
};

/*
struct FSystem
{
	function<void(struct FApp&)> Run;
};

enum class EScheduleLabel
{
	Startup,
	Update,
	MAX,
};

struct FApp
{
	FEntities Entities;
	FArchetypes Archetypes;
	array<vector<FSystem>, static_cast<size_t>(EScheduleLabel::MAX)> Systems;

	//template<typename ...Ts>
	//FApp& add_systems(EScheduleLabel, Ts...);
	template<typename ...Ts>
	FApp& AddSystem(EScheduleLabel ScheduleLabel, void (*System)(Ts...))
	{
		size_t i = static_cast<size_t>(ScheduleLabel);
		if (static_cast<size_t>(EScheduleLabel::MAX) <= i)
		{
			cerr << "illegal operand ScheduleLabel=" << i << "\n";
			return *this;
		}

		Systems[static_cast<size_t>(ScheduleLabel)].emplace_back(FSystem{
			[System](struct FApp& App)
			{
				System(Ts(App)...);
			}
			});
		return *this;
	}

	FApp& Run()
	{
		for (auto& schedule : Systems)
		{
			for (auto& system : schedule)
			{
				system.Run(*this);
			}
		}
		return *this;
	}
};

template<typename ...Ts>
struct TQuery
{
	FApp& App;

	TQuery(FApp& App) : App(App)
	{

		//std::tuple<vector<Ts>&...> components = { App.Components.GetComponents<Ts>()... };
	}

	struct Iterator
	{
		int32 i = 0;
		Iterator(int32 i) : i(i) {}
		Iterator& operator++()
		{
			i++;
			return *this;
		}
		std::tuple<Ts&...> operator*()
		{
			return std::tie(*(Ts*)nullptr...);
		}
		friend bool operator== (const Iterator& a, const Iterator& b)
		{
			return a.i == b.i;
		}
	};

	Iterator begin() { return Iterator(0); }
	Iterator end() { return Iterator(10); } // 200 is out of bounds
};
*/

UCLASS()
class UECSSubsystem : public UEngineSubsystem
{
	GENERATED_BODY()
public:
	// Begin USubsystem
	virtual void Initialize(FSubsystemCollectionBase& Collection) override;
	virtual void Deinitialize() override;
	// End USubsystem

	static void RunChecks();
};

//UE_ENABLE_OPTIMIZATION
