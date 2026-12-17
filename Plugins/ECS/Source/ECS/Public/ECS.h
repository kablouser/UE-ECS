// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "Modules/ModuleManager.h"
#include "Misc/Optional.h"
//#include "Platform.h"
#include <typeindex>
#include "ECS.generated.h"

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
	enum class EScheduleLabel
	{
		Startup,
		Update,
		MAX,
	};

	struct FEngine;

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

		TTypeAgnosticArray(int32 Num = 0);
		~TTypeAgnosticArray() override;
		void Add() override;
		void RemoveAt(int32 Index) override;
		TUniquePtr<ITypeAgnosticArray> NewArrayWithElement(int32 Index);
		void CopyElement(ITypeAgnosticArray* FromArray, int32 FromIndex, int32 IntoIndex);
	};

	struct FEntity
	{
		int32 Index = -1;
		int32 Version = -1;

		bool operator==(const FEntity&) const = default;
		bool IsMaybeValid() const { return 0 <= Index && 0 <= Version; }
	};

	uint32 GetTypeHash(const FEntity& Entity);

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

		template<typename ...Ts>
		void NewComponentArrays(int32 ArrayNum);

		template<typename T>
		TOptional<TArray<TRemoveRefConstType<T>>*> GetComponentsOfType() const;

		template<typename T>
		bool SetComponentAtIndex(int32 Index, T&& Component);
	};

	template<typename ...Ts>
	struct TQuery
	{
		using InnerTypes = TParameterPack<Ts...>;

		template<typename ...WithoutTypes>
		struct Without : public TQuery<Ts...>
		{
			using InnerTypes = TParameterPack<Ts...>;
			Without(struct FEngine&);
		};

		struct TQueryIterator
		{
			TQuery<Ts...>& Collection;
			// index into FArchetypeComponentOfTypesResult::ArchetypeComponentsRefs
			int32 ArchetypeIndex;
			// index into component arrays
			int32 ComponentIndex;

			TQueryIterator(TQuery<Ts...>& InCollection, bool bIsBegin);

			// TTuple<std::remove_reference_t<Ts>*...>
			TTuple<FEntity, TTuple<Ts*...>> operator*() const;

			// Prefix increment
			TQueryIterator& operator++();

			bool operator== (const TQueryIterator& other) const;
			bool operator!= (const TQueryIterator& other) const;

			bool IsValid() const;
		};

		struct FArchetypeComponentsRef
		{
			TArray<FEntity>* Entities = nullptr;
			TTuple<TArray<TRemoveRefConstType<Ts>>*...> Components;
		};
		TArray<FArchetypeComponentsRef> ArchetypeComponentsRefs;
		FEngine* Engine = nullptr;

		TQueryIterator begin();
		TQueryIterator end();

		TQuery() = default;
		TQuery(FEngine&);

		// may be R or RW
		TOptional<TTuple<Ts*...>> Get(const FEntity& Entity) const;
		bool Contains(const FEntity& Entity) const;
	};

	struct FArchetypeComponentIndex
	{
		int32 ArchetypeIndex = -1;
		int32 ComponentIndex = -1;
		bool IsMaybeValid() const { return 0 <= ArchetypeIndex && 0 <= ComponentIndex; }
	};

	struct ISystem
	{
		FName Name;
		TSet<std::type_index> WriteOnlyTypes;
		TSet<std::type_index> ReadOnlyTypes;

		ISystem(FName&& InName) : Name(InName) {};
		virtual ~ISystem() {}
		virtual void Run(FEngine&) = 0;
	};

	template<typename ...Ts>
	struct FSystem : ISystem
	{
		void (*System)(Ts...);

		FSystem(FName&& InName, void (*InSystem)(Ts...));

		virtual void Run(FEngine& Engine) override;
	};

	struct FEngine
	{
		// length = entities
		TArray<int32> EntityVersions;
		// entity indices which are free
		TArray<int32> EntityNotUsingStack;
		TArray<FArchetype> Archetypes;
		// Set of types maps to an archetype
		// Arrays must be unique and sorted
		TMap<TArray<std::type_index>, int32> TypesToArchetypeIndex;
		// a type maps to every archetype which contains it
		TMap<std::type_index, TArray<int32>> TypeToArchetypeIndices;
		// one to one mapping to entities
		TArray<FArchetypeComponentIndex> EntityToIndex;
		TStaticArray<TArray<TUniquePtr<ISystem>>, (uint32)EScheduleLabel::MAX> Systems;
		///////////////////////////////////////////////////////////////////////////////
		bool IsValidEntity(const FEntity& Entity) const;
		// component arrays are not initialised
		int32 GetArchetypeIndexNoComponents(TArray<std::type_index>& Types, bool& bIsNewArchetype);
		template<typename ...Ts>
		int32 GetArchetypeIndex();
		template<typename ...Ts>
		void NewEntityInternal(const FEntity& Entity, Ts&&... Components);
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
			AddTypes&&... AddComponents);
		template<typename T>
		TOptional<T*> GetComponentOfEntityReadWrite(const FEntity& Entity) const;
		template<typename T>
		TOptional<const T*> GetComponentOfEntityReadOnly(const FEntity& Entity) const;
		// Return : ONLY SAFE IF ARCHETYPES STAYS SAME!
		template<
			bool bUseWithout,
			typename... WithTypes,
			typename... WithoutTypes>
		TQuery<WithTypes...> GetComponentsOfTypesInternal(
			TParameterPack<WithTypes...>,
			TParameterPack<WithoutTypes...>);
		// Return : ONLY SAFE IF ARCHETYPES STAYS SAME!
		template<typename ...Ts>
		TQuery<Ts...> GetComponentsOfTypes();
		// TODO consider
		//template<typename ...Ts>
		//TTuple<Ts*...> GetComponentsOfEntity(FEntity& Entity, TSet<int32>& ArchetypeIndexWhitelist, FEntities& Entities)
		//{
		//	if (!Entity.IsMaybeValid() ||
		//		!Entities.IsValid(Entity) ||
		//		EntityToIndex.IsValidIndex(Entity.Index))
		//	{

		//	}

		//	if (Entity.Index)

		//	return GetComponentsOfTypesInternal<false>(
		//		TParameterPack<Ts...>{},
		//		TParameterPack<void>{});
		//}
		///////////////////////////////////////////////////////////////////////////////
		FEngine& Run();
		template<typename ...Ts>
		FEngine& AddSystem(EScheduleLabel ScheduleLabel, void (*System)(Ts...));
		template<typename ...Ts>
		FEngine& AddSystems(EScheduleLabel ScheduleLabel, Ts... Systems);
		FEntity NewEntity();
		bool DestroyEntity(const FEntity& Entity, bool bDestroyEntityVersion = true);
		template<typename ...Ts>
		FEntity NewEntityWithComps(Ts&&... Components);
	};

	void CreateTypesSet(TArray<std::type_index>& Types);

	template<typename ...Ts>
	void GetWriteOnlyTypes(TSet<std::type_index>& OutTypes, TParameterPack<Ts...> = {});
	template<typename ...Ts>
	void GetReadOnlyTypes(TSet<std::type_index>& OutTypes, TParameterPack<Ts...> = {});
}
