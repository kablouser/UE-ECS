#include "ECS.h"
// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

namespace ECS
{
	template<typename T>
	TTypeAgnosticArray<T>::TTypeAgnosticArray(int32 Num) { Array.SetNum(Num); }
	template<typename T>
	TTypeAgnosticArray<T>::~TTypeAgnosticArray() {}
	template<typename T>
	void TTypeAgnosticArray<T>::Add()
	{
		Array.AddDefaulted();
	}
	template<typename T>
	void TTypeAgnosticArray<T>::RemoveAt(int32 Index)
	{
		Array.RemoveAt(Index);
	}
	template<typename T>
	TUniquePtr<ITypeAgnosticArray> TTypeAgnosticArray<T>::NewArrayWithElement(int32 Index)
	{
		TUniquePtr<TTypeAgnosticArray<T>> Result = MakeUnique<TTypeAgnosticArray<T>>();
		Result->Array.Add(Array[Index]);
		return Result;
	}
	template<typename T>
	void TTypeAgnosticArray<T>::CopyElement(ITypeAgnosticArray* FromArray, int32 FromIndex, int32 IntoIndex)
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
	////////////////////////////////////////////////////////////////////////////////////////////
	template<typename ...Ts>
	void FArchetype::NewComponentArrays(int32 ArrayNum)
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
	TOptional<TArray<TRemoveRefConstType<T>>*> FArchetype::GetComponentsOfType() const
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
	bool FArchetype::SetComponentAtIndex(int32 Index, T&& Component)
	{
		TOptional<TArray<TRemoveRefConstType<T>>*> OptionalComponents = GetComponentsOfType<T>();
		if (OptionalComponents.IsSet())
		{
			(*OptionalComponents.GetValue())[Index] = MoveTemp(Component);
			return true;
		}
		return false;
	}
	////////////////////////////////////////////////////////////////////////////////////////////
	template<typename ...WithTypes>
	template<typename ...WithoutTypes>
	TQuery<WithTypes...>::Without<WithoutTypes...>::Without(FEngine& Engine)
	{
		TQuery<WithTypes...> Temp = Engine.GetComponentsOfTypesInternal<true>(
			TParameterPack<WithTypes...>{},
			TParameterPack<WithoutTypes...>{});
		ArchetypeComponentsRefs = MoveTemp(Temp.ArchetypeComponentsRefs);
	}
	////////////////////////////////////////////////////////////////////////////////////////////
	template<typename ...Ts>
	TQuery<Ts...>::TQueryIterator::TQueryIterator(TQuery<Ts...>& InCollection, bool bIsBegin) :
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
	template<typename ...Ts>
	TTuple<FEntity, TTuple<Ts*...>> TQuery<Ts...>::TQueryIterator::operator*() const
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
	template<typename ...Ts>
	TQuery<Ts...>::TQueryIterator& TQuery<Ts...>::TQueryIterator::operator++()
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
	template<typename ...Ts>
	bool TQuery<Ts...>::TQueryIterator::operator==(const TQuery<Ts...>::TQueryIterator& other) const
	{
		return &Collection == &other.Collection && ArchetypeIndex == other.ArchetypeIndex && ComponentIndex == other.ComponentIndex;
	};
	template<typename ...Ts>
	bool TQuery<Ts...>::TQueryIterator::operator!=(const TQuery<Ts...>::TQueryIterator& other) const
	{
		return &Collection != &other.Collection || ArchetypeIndex != other.ArchetypeIndex || ComponentIndex != other.ComponentIndex;
	};
	template<typename ...Ts>
	bool TQuery<Ts...>::TQueryIterator::IsValid() const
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
	template<typename ...Ts>
	bool operator==(const struct TQuery<Ts...>::TQueryIterator& a, const struct TQuery<Ts...>::TQueryIterator& b)
	{
		return
			&a.Collection == &b.Collection &&
			a.ArchetypeIndex == b.ArchetypeIndex &&
			a.ComponentIndex == b.ComponentIndex;
	};
	template<typename ...Ts>
	bool operator!=(const struct TQuery<Ts...>::TQueryIterator& a, const struct TQuery<Ts...>::TQueryIterator& b)
	{
		return
			&a.Collection != &b.Collection ||
			a.ArchetypeIndex != b.ArchetypeIndex ||
			a.ComponentIndex != b.ComponentIndex;
	};
	////////////////////////////////////////////////////////////////////////////////////////////
	template<typename ...Ts>
	TQuery<Ts...>::TQueryIterator TQuery<Ts...>::begin() { return TQueryIterator(*this, true); }
	template<typename ...Ts>
	TQuery<Ts...>::TQueryIterator TQuery<Ts...>::end() { return TQueryIterator(*this, false); }
	template<typename ...Ts>
	TQuery<Ts...>::TQuery(FEngine& InEngine)
	{
		*this = InEngine.GetComponentsOfTypes<Ts...>();
		Engine = &InEngine;
	}
	// TODO IMPL
	template<typename ...Ts>
	TOptional<TTuple<Ts*...>> TQuery<Ts...>::Get(const FEntity& Entity) const
	{
		if (Engine->IsValidEntity(Entity))
		{
			//Engine->
		}
		//std::remove_const_t<Ts...>?
		return TOptional<TTuple<Ts*...>>();
	}
	// TODO IMPL
	template<typename ...Ts>
	bool TQuery<Ts...>::Contains(const FEntity& Entity) const
	{
		return false;
	}
	////////////////////////////////////////////////////////////////////////////////////////////
	template<typename ...Ts>
	FSystem<Ts...>::FSystem(FName&& InName, void (*InSystem)(Ts...)) :
		ISystem(MoveTemp(InName)),
		System(InSystem)
	{
		([&]
		{
			GetWriteOnlyTypes(WriteOnlyTypes, Ts::InnerTypes());
			GetReadOnlyTypes(ReadOnlyTypes, Ts::InnerTypes());
		} (), ...);
	}
	template<typename ...Ts>
	void FSystem<Ts...>::Run(FEngine& Engine)
	{
		System(Ts(Engine)...);
	}
	////////////////////////////////////////////////////////////////////////////////////////////
	template<typename ...Ts>
	int32 FEngine::GetArchetypeIndex()
	{
		bool bIsNewArchetype = false;
		TArray<std::type_index> Types{ std::type_index(typeid(TRemoveRefConstType<Ts>))... };
		int32 Result = GetArchetypeIndexNoComponents(Types, bIsNewArchetype);
		if (bIsNewArchetype)
		{
			Archetypes[Result].NewComponentArrays<Ts...>(0);
		}
		return Result;
	}
	template<typename ...Ts>
	void FEngine::NewEntityInternal(const FEntity& Entity, Ts&&... Components)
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
	// Not for updating component data.
	// Updates entity archetype given types removed and added. Changes archetype once if indeed types have changed.
	// RemoveTypes is applied first then AddTypes.
	//
	// Example:
	template<
		typename... RemoveTypes,
		typename... AddTypes>
	bool FEngine::UpdateEntity(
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
				NewArchetype.NewComponentArrays<AddTypes...>(1);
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

			ensure(DestroyEntity(Entity, false));
			*ArchetypeComponentIndex = NewArchetypeComponentIndex;
		}

		// move in new components
		(Archetypes[ArchetypeComponentIndex->ArchetypeIndex].SetComponentAtIndex(
			ArchetypeComponentIndex->ComponentIndex, MoveTemp(AddComponents)), ...);
		return bTypesChanged;
	}
	template<typename T>
	TOptional<T*> FEngine::GetComponentOfEntityReadWrite(const FEntity& Entity) const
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
	template<typename T>
	TOptional<const T*> FEngine::GetComponentOfEntityReadOnly(const FEntity& Entity) const
	{
		return TOptional<const T*>(GetComponentOfEntityReadWrite<T>(Entity).Get(nullptr));
	}
	// Return : ONLY SAFE IF ARCHETYPES STAYS SAME!
	template<
		bool bUseWithout,
		typename... WithTypes,
		typename... WithoutTypes>
	TQuery<WithTypes...> FEngine::GetComponentsOfTypesInternal(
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
	// Return : ONLY SAFE IF ARCHETYPES STAYS SAME!
	template<typename ...Ts>
	TQuery<Ts...> FEngine::GetComponentsOfTypes()
	{
		return GetComponentsOfTypesInternal<false>(
			TParameterPack<Ts...>{},
			TParameterPack<void>{});
	}
	////////////////////////////////////////////////////////////////////////////////////////////
	template<typename ...Ts>
	FEngine& FEngine::AddSystem(EScheduleLabel ScheduleLabel, void (*System)(Ts...))
	{
		if (!ensure(ScheduleLabel < EScheduleLabel::MAX))
		{
			return *this;
		}

		TUniquePtr<ISystem>& UniqueSystem = Systems[static_cast<size_t>(ScheduleLabel)].AddDefaulted_GetRef();
		UniqueSystem = MakeUnique<FSystem<Ts...>>(FName(), System);

		return *this;
	}
	template<typename ...Ts>
	FEngine& FEngine::AddSystems(EScheduleLabel ScheduleLabel, Ts... Systems)
	{
		(AddSystem(ScheduleLabel, Systems), ...);
		return *this;
	}
	template<typename ...Ts>
	FEntity FEngine::NewEntityWithComps(Ts&&... Components)
	{
		FEntity Result = NewEntity();
		NewEntityInternal(Result, Forward<Ts>(Components)...);
		return Result;
	}
	////////////////////////////////////////////////////////////////////////////////////////////
	template<typename ...Ts>
	void GetWriteOnlyTypes(TSet<std::type_index>& OutTypes, TParameterPack<Ts...>)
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
	void GetReadOnlyTypes(TSet<std::type_index>& OutTypes, TParameterPack<Ts...>)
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
}
