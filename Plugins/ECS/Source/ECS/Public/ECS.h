// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "Modules/ModuleManager.h"
#include "Misc/Optional.h"
//#include "Platform.h"
#include <typeindex>
#include "ECS.generated.h"

//UE_DISABLE_OPTIMIZATION
// TODO ensure you cant do queries with T& and const T because type id doesn't care but our templates do

class FECSModule : public IModuleInterface
{
};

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

namespace std
{
	uint32 GetTypeHash(const std::type_index& Other);
}

namespace ECS
{
	// convience for template programming
	template <typename... Ts>
	struct TParameterPack {};

	// strips away ref then const
	template <typename T>
	struct TRemoveRefConst
	{
		using type = std::remove_const_t<std::remove_reference_t<T>>;
	};
	template <typename T>
	using TRemoveRefConstType = typename TRemoveRefConst<T>::type;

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

		FEntity NewInternal();
		bool IsValid(const FEntity& Entity) const;
		bool DestroyInternal(const FEntity& Entity);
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
		int32 NewEntity(const FEntity& Entity);
		bool DestroyEntity(int32 ComponentIndex, const FEntity& Entity);

		template<typename ...Ts>
		void CreateComponentArrays(int32 ArrayNum)
		{
			([&]
			{
				if (std::is_empty_v<Ts>)
					return;

				int32 TypeIndex = Algo::BinarySearch(Types, std::type_index(typeid(TRemoveRefConstType<Ts>)));
				if (TypeIndex != INDEX_NONE && TypeToComponents[TypeIndex] == nullptr)
				{
					TypeToComponents[TypeIndex] = MakeUnique<TTypeAgnosticArray<TRemoveRefConstType<Ts>>>(ArrayNum);
				}
			} (), ...);
		}

		template<typename T>
		TOptional<TArray<TRemoveRefConstType<T>>*> GetComponentsOfType() const
		{
			if (std::is_empty_v<T>)
				return {};

			int32 TypeIndex = Algo::BinarySearch(Types, std::type_index(typeid(TRemoveRefConstType<T>)));
			if (TypeIndex != INDEX_NONE)
			{
				TTypeAgnosticArray<TRemoveRefConstType<T>>* Components = reinterpret_cast<TTypeAgnosticArray<TRemoveRefConstType<T>>*>(TypeToComponents[TypeIndex].Get());
				if (ensure(Components != nullptr))
					return &Components->Array;
			}

			return {};
		}

		template<typename T>
		bool SetComponentAtIndex(int32 Index, T&& Component)
		{
			TOptional<TArray<TRemoveRefConstType<T>>*> OptionalComponents = GetComponentsOfType<T>();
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

	template<typename ...Ts>
	struct TQuery
	{
		template<typename ...WithoutTypes>
		struct Without : public TQuery<Ts...>
		{
			Without(struct FRunner&);
		};

		struct TQueryIterator
		{
			TQuery<Ts...>& Collection;
			// index into FArchetypeComponentOfTypesResult::ArchetypeComponentsRefs
			int32 ArchetypeIndex;
			// index into component arrays
			int32 ComponentIndex;

			TQueryIterator(TQuery<Ts...>& InCollection, bool bIsBegin) :
				Collection(InCollection),
				ArchetypeIndex(0),
				ComponentIndex(0)
			{
				if (bIsBegin)
				{
					if (!IsValid())
					{
						// try find first valid index
						++(*this);
					}
				}
				else
				{
					ArchetypeIndex = Collection.ArchetypeComponentsRefs.Num();
				}
			}

			// TTuple<std::remove_reference_t<Ts>*...>
			TTuple<FEntity, TTuple<Ts*...>> operator*() const
			{
				const FArchetypeComponentsRef& Refs = Collection.ArchetypeComponentsRefs[ArchetypeIndex];
				return MakeTuple(
					(*Refs.Entities)[ComponentIndex],
					TransformTuple(Refs.Components,
						// TODO is T const or not?
						[ComponentIndex = this->ComponentIndex]<typename T>(TArray<T>*Components) -> T*
						{
							if (Components)
							{
								return &(*Components)[ComponentIndex];
							}
							return nullptr;
						})
				);
			}

			// Prefix increment
			TQueryIterator& operator++()
			{
				if (Collection.ArchetypeComponentsRefs.Num() <= ArchetypeIndex)
				{
					ArchetypeIndex = Collection.ArchetypeComponentsRefs.Num();
					ComponentIndex = 0;
					return *this;
				}

				++ComponentIndex;

				while (!IsValid())
				{
					if (Collection.ArchetypeComponentsRefs[ArchetypeIndex].Entities == nullptr ||
						!Collection.ArchetypeComponentsRefs[ArchetypeIndex].Entities->IsValidIndex(ComponentIndex))
					{
						++ArchetypeIndex;
						ComponentIndex = 0;
						if (Collection.ArchetypeComponentsRefs.Num() <= ArchetypeIndex)
						{
							return *this;
						}
					}
					else
					{
						++ComponentIndex;
					}
				}

				return *this;
			}

			bool IsValid() const
			{
				if (!Collection.ArchetypeComponentsRefs.IsValidIndex(ArchetypeIndex))
					return false;

				const FArchetypeComponentsRef& Refs = Collection.ArchetypeComponentsRefs[ArchetypeIndex];
				if (Refs.Entities == nullptr ||
					!Refs.Entities->IsValidIndex(ComponentIndex) ||
					!(*Refs.Entities)[ComponentIndex].IsMaybeValid())
					return false;

				return true;
			}

			friend bool operator== (const TQueryIterator& a, const TQueryIterator& b)
			{
				return
					&a.Collection == &b.Collection &&
					a.ArchetypeIndex == b.ArchetypeIndex &&
					a.ComponentIndex == b.ComponentIndex;
			};
			friend bool operator!= (const TQueryIterator& a, const TQueryIterator& b)
			{
				return
					&a.Collection != &b.Collection ||
					a.ArchetypeIndex != b.ArchetypeIndex ||
					a.ComponentIndex != b.ComponentIndex;
			};
		};

		struct FArchetypeComponentsRef
		{
			TArray<FEntity>* Entities = nullptr;
			TTuple<TArray<TRemoveRefConstType<Ts>>*...> Components;
		};
		TArray<FArchetypeComponentsRef> ArchetypeComponentsRefs;

		TQueryIterator begin() { return TQueryIterator(*this, true); }
		TQueryIterator end() { return TQueryIterator(*this, false); }

		TQuery() = default;
		TQuery(struct FRunner&);
		static void GetWriteOnlyTypes(TSet<std::type_index>& OutTypes);
		static void GetReadOnlyTypes(TSet<std::type_index>& OutTypes);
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
			TArray<std::type_index> Types{ std::type_index(typeid(TRemoveRefConstType<Ts>))... };
			int32 Result = GetArchetypeIndexNoComponents(Types, bIsNewArchetype);
			if (bIsNewArchetype)
			{
				Archetypes[Result].CreateComponentArrays<Ts...>(0);
			}
			return Result;
		}

		// DONE
		template<typename ...Ts>
		void NewEntityInternal(const FEntity& Entity, Ts&&... Components)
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
		bool DestroyEntityInternal(const FEntity& Entity);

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
			TParameterPack<RemoveTypes...>,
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
					ChangeTypes.RemoveSingle(std::type_index(typeid(TRemoveRefConstType<RemoveTypes>)));
				} (), ...);

			([&]
				{
					ChangeTypes.Add(std::type_index(typeid(TRemoveRefConstType<AddTypes>)));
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
					.ComponentIndex = NewArchetype.NewEntity(Entity)
				};

				if (bIsNewArchetype)
				{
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

				ensure(OldArchetype.DestroyEntity(ArchetypeComponentIndex->ComponentIndex, Entity));
				*ArchetypeComponentIndex = NewArchetypeComponentIndex;
			}

			// move in new components
			(Archetypes[ArchetypeComponentIndex->ArchetypeIndex].SetComponentAtIndex(
				ArchetypeComponentIndex->ComponentIndex, MoveTemp(AddComponents)), ...);
			return bTypesChanged;
		}

		// DONE
		template<typename T>
		TOptional<T*> GetComponentOfEntityReadWrite(const FEntity& Entity) const
		{
			if (!EntityToIndex.IsValidIndex(Entity.Index)) return {};
			const FArchetypeComponentIndex& ArchetypeComponentIndex = EntityToIndex[Entity.Index];
			check(ArchetypeComponentIndex.IsMaybeValid());

			if (!ensure(Archetypes.IsValidIndex(ArchetypeComponentIndex.ArchetypeIndex))) return {};
			const FArchetype& Archetype = Archetypes[ArchetypeComponentIndex.ArchetypeIndex];

			check(
				Archetype.Entities.IsValidIndex(ArchetypeComponentIndex.ComponentIndex) &&
				Archetype.Entities[ArchetypeComponentIndex.ComponentIndex] == Entity);

			TOptional<TArray<T>*> OptionalComponents = Archetype.GetComponentsOfType<T>();
			if (OptionalComponents.Get(nullptr) == nullptr) return {};

			TArray<T>& Components = *OptionalComponents.GetValue();
			if (!ensure(Components.IsValidIndex(ArchetypeComponentIndex.ComponentIndex))) return {};

			return &Components[ArchetypeComponentIndex.ComponentIndex];
		}

		// DONE
		template<typename T>
		TOptional<const T*> GetComponentOfEntityReadOnly(const FEntity& Entity) const
		{
			return TOptional<const T*>(GetComponentOfEntityReadWrite<T>(Entity).Get(nullptr));
		}

		// DONE
		// Return : ONLY SAFE IF ARCHETYPES STAYS SAME!
		template<
			bool bUseWithout,
			typename... WithTypes,
			typename... WithoutTypes>
		TQuery<WithTypes...> GetComponentsOfTypesInternal(
			TParameterPack<WithTypes...>,
			TParameterPack<WithoutTypes...>)
		{
			TQuery<WithTypes...> Result;

			const TArray<int32>* WithArchetypeIndices[sizeof...(WithTypes)] =
			{ TypeToArchetypeIndices.Find(std::type_index(typeid(TRemoveRefConstType<WithTypes>)))... };

			TOptional<TSet<int32>> ResultArchetypeIndices;
			for (const TArray<int32>* ArchetypeIndicesI : WithArchetypeIndices)
			{
				if (ArchetypeIndicesI == nullptr)
				{
					continue;
				}

				ResultArchetypeIndices = ResultArchetypeIndices.IsSet() ?
					ResultArchetypeIndices.GetValue().Intersect(TSet<int32>(*ArchetypeIndicesI)) :
					TSet<int32>(*ArchetypeIndicesI);
			}

			if (ResultArchetypeIndices.IsSet())
			{
				TSet<int32> WithoutSet;
				if (bUseWithout)
				{
					const TArray<int32>* WithoutArchetypeIndices[sizeof...(WithoutTypes)] =
					{ TypeToArchetypeIndices.Find(std::type_index(typeid(TRemoveRefConstType<WithoutTypes>)))... };

					for (const TArray<int32>* ArchetypeIndicesI : WithoutArchetypeIndices)
					{
						if (ArchetypeIndicesI == nullptr)
						{
							continue;
						}

						WithoutSet.Append(*ArchetypeIndicesI);
					}
				}

				for (int32 ArchetypeIndex : ResultArchetypeIndices.GetValue())
				{
					if (WithoutSet.Contains(ArchetypeIndex))
					{
						continue;
					}

					FArchetype& Archetype = Archetypes[ArchetypeIndex];
					auto& ResultArchetypeComponentsRefs = Result.ArchetypeComponentsRefs.AddDefaulted_GetRef();

					if ((ResultArchetypeComponentsRefs.Entities = &Archetype.Entities))
					{
						ResultArchetypeComponentsRefs.Components = MakeTuple(Archetype.GetComponentsOfType<WithTypes>().Get(nullptr)...);
					}
				}
			}
			return Result;
		}

		// DONE
		// Return : ONLY SAFE IF ARCHETYPES STAYS SAME!
		template<typename ...Ts>
		TQuery<Ts...> GetComponentsOfTypes()
		{
			return GetComponentsOfTypesInternal<false>(
				TParameterPack<Ts...>{},
				TParameterPack<void>{});
		}
	};

	enum class EScheduleLabel
	{
		Startup,
		Update,
		MAX,
	};

	struct FRunner;

	struct ISystem
	{
		FName Name;
		TSet<std::type_index> WriteOnlyTypes;
		TSet<std::type_index> ReadOnlyTypes;

		ISystem(FName&& InName) : Name(InName) {};
		virtual ~ISystem() {}
		virtual void Run(FRunner&) = 0;
	};

	template<typename ...Ts>
	struct FSystem : ISystem
	{
		void (*System)(Ts...);

		FSystem(FName&& InName, void (*InSystem)(Ts...)) :
			ISystem(MoveTemp(InName)),
			System(InSystem)
		{
			([&]
			{
				Ts::GetWriteOnlyTypes(WriteOnlyTypes);
				Ts::GetReadOnlyTypes(ReadOnlyTypes);
			} (), ...);
		}

		virtual void Run(FRunner& Runner) override
		{
			System(Ts(Runner)...);
		}
	};

	struct FRunner
	{
		FEntities Entities;
		FArchetypes Archetypes;
		TStaticArray<TArray<TUniquePtr<ISystem>>, (uint32)EScheduleLabel::MAX> Systems;

		FRunner& Run();

		//template<typename ...Ts>
		//FRunner& add_systems(EScheduleLabel, Ts...);
		template<typename ...Ts>
		FRunner& AddSystem(EScheduleLabel ScheduleLabel, void (*System)(Ts...))
		{
			if (!ensure(ScheduleLabel < EScheduleLabel::MAX))
			{
				return *this;
			}

			TUniquePtr<ISystem>& UniqueSystem = Systems[static_cast<size_t>(ScheduleLabel)].AddDefaulted_GetRef();
			UniqueSystem = MakeUnique<FSystem<Ts...>>(FName(), System);

			return *this;
		}

		FEntity NewEntity();
		bool DestroyEntity(const FEntity& Entity);

		template<typename ...Ts>
		FEntity NewEntityWithComps(Ts&&... Components)
		{
			FEntity Result = Entities.NewInternal();
			Archetypes.NewEntityInternal(Result, Forward<Ts>(Components)...);
			return Result;
		}
	};

	template<typename ...Ts>
	TQuery<Ts...>::TQuery(FRunner& Runner)
	{
		*this = Runner.Archetypes.GetComponentsOfTypes<Ts...>();
	}

	template<typename ...Ts>
	inline void TQuery<Ts...>::GetWriteOnlyTypes(TSet<std::type_index>& OutTypes)
	{
		OutTypes.Reset();
		([&]
		{
			if (!std::is_const_v<std::remove_reference_t<Ts>>)
			{
				OutTypes.Add(std::type_index(typeid(Ts)));
			}
		} (), ...);
	}

	template<typename ...Ts>
	inline void TQuery<Ts...>::GetReadOnlyTypes(TSet<std::type_index>& OutTypes)
	{
		OutTypes.Reset();
		([&]
		{
			if (std::is_const_v<std::remove_reference_t<Ts>>)
			{
				OutTypes.Add(std::type_index(typeid(Ts)));
			}
		} (), ...);
	}

	template<typename ...WithTypes>
	template<typename ...WithoutTypes>
	TQuery<WithTypes...>::Without<WithoutTypes...>::Without(FRunner& Runner)
	{
		TQuery<WithTypes...> Temp = Runner.Archetypes.GetComponentsOfTypesInternal<true>(
			TParameterPack<WithTypes...>{},
			TParameterPack<WithoutTypes...>{});
		ArchetypeComponentsRefs = MoveTemp(Temp.ArchetypeComponentsRefs);
	}
}
