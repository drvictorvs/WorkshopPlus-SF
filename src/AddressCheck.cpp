#include "AddressCheck.h"

#include "GameIDs.h"

namespace WSA::Address
{
	namespace
	{
		// Reads IDDB's lookup tables without calling offset(). get_id2offset() is protected; a pointer to
		// it may be formed through a derived class, then called on the real IDDB object.
		struct IDDBPeek : REL::IDDB
		{
			static std::span<std::uint32_t> V5(const REL::IDDB& a_db)
			{
				constexpr auto fn = &IDDBPeek::get_id2offset<std::uint32_t>;
				return (a_db.*fn)();
			}

			static std::span<REL::IDDB::MAPPING> V0(const REL::IDDB& a_db)
			{
				constexpr auto fn = &IDDBPeek::get_id2offset<REL::IDDB::MAPPING>;
				return (a_db.*fn)();
			}
		};

		// The same checks IDDB's constructor makes before it would call REX::FAIL: the plugin sits in
		// Data/SFSE/Plugins, and versionlib-<game version>.bin is there with a supported format.
		bool DatabaseLoadable()
		{
			wchar_t buffer[REX::W32::MAX_PATH]{};
			REX::W32::GetModuleFileNameW(REX::W32::GetCurrentModule(), buffer, REX::W32::MAX_PATH);
			const std::filesystem::path plugin(buffer);

			auto loader = plugin.parent_path().parent_path().filename().wstring();
			std::ranges::transform(loader, loader.begin(), [](wchar_t c) { return static_cast<wchar_t>(std::towupper(c)); });
			if (loader != L"SFSE") {
				REX::ERROR("Plugin is not inside an SFSE folder ({}); Address Library cannot be located",
					plugin.parent_path().string());
				return false;
			}

			const auto version = REX::FModule::GetExecutingModule().GetFileVersion();
			const auto path = plugin.parent_path() / std::format(L"versionlib-{}.bin", version.wstring(L"-"));

			std::error_code ec;
			if (!std::filesystem::exists(path, ec)) {
				REX::ERROR("Address Library for game version {} not found ({})", version.string(), path.string());
				return false;
			}

			std::ifstream file(path, std::ios::binary);
			std::uint32_t format = 0;
			if (!file.read(reinterpret_cast<char*>(&format), sizeof(format))) {
				REX::ERROR("Could not read the Address Library file {}", path.string());
				return false;
			}
			if (format != 1 && format != 2 && format != 5) {
				REX::ERROR("Unsupported Address Library format {} in {}", format, path.string());
				return false;
			}
			return true;
		}

		bool DatabaseOK()
		{
			static const bool ok = DatabaseLoadable();
			return ok;
		}
	}

	bool IsPresent(std::uint64_t a_id)
	{
		if (a_id == 0 || !DatabaseOK()) {
			return false;
		}
		const auto* db = REL::IDDB::GetSingleton();
		if (!db) {
			return false;
		}

		if (const auto v5 = IDDBPeek::V5(*db); !v5.empty()) {
			return a_id < v5.size() && v5[a_id] != 0;
		}

		const auto v0 = IDDBPeek::V0(*db);
		const auto it = std::ranges::lower_bound(v0, a_id, {}, &REL::IDDB::MAPPING::id);
		return it != v0.end() && it->id == a_id && it->offset != 0;
	}

	bool AllPresent(std::string* a_missing)
	{
		static std::string missing;
		static const bool  ok = []() {
			struct Need
			{
				std::uint64_t id;
				const char*   name;
			};
			// Everything in GameIDs.h.
			const Need needs[]{
				{ GameID::ScannerWorkshopLookup.id(), "scanner workshop lookup" },
				{ GameID::kAvailabilityA.function.id(), GameID::kAvailabilityA.name },
				{ GameID::kAvailabilityB.function.id(), GameID::kAvailabilityB.name },
				{ GameID::kAvailabilityC.function.id(), GameID::kAvailabilityC.name },
				{ GameID::kButtonPressed.function.id(), GameID::kButtonPressed.name },
				{ GameID::kScannerClosed.function.id(), GameID::kScannerClosed.name },
				{ GameID::WorkshopKeyword.id(), "Workshop keyword" },
				{ GameID::HasKeyword.id(), "TESObjectREFR::HasKeyword" },
				{ GameID::LookupByID.id(), "TESForm::LookupByID" },
				{ GameID::DataHandlerSingleton.id(), "TESDataHandler singleton" },
				{ GameID::CreateReference.id(), "create reference" },
				{ GameID::NewRefrDataVtable.id(), "NEW_REFR_DATA vtable" },
				{ GameID::GetSmartPointer.id(), "GetSmartPointer" },
				{ GameID::TESForm_DecRefCount.id(), "TESForm::DecRefCount" },
				{ GameID::PlayerSingleton.id(), "PlayerCharacter singleton" },
				{ GameID::InvalidRefHandle.id(), "invalid reference handle" },
				{ GameID::kPickFilter.function.id(), GameID::kPickFilter.name },
				{ GameID::PickFilter.id(), "workshop pick filter" },
				{ GameID::ItemTable.id(), "workshop item table" },
				{ GameID::ItemTableWorkshopHandle.id(), "workshop item table's workshop" },
				{ GameID::BuildItemTable.id(), "build workshop item table" },
				{ GameID::SetLinkedRef.id(), "TESObjectREFR::SetLinkedRef" },
				{ GameID::GetLinkedRef.id(), "ExtraDataList linked ref" },
				{ GameID::GetExtraData.id(), "ExtraDataList::GetByType" },
				{ GameID::WorkshopItemKeyword.id(), "WorkshopItem keyword" },
				{ GameID::OutpostStatus.id(), "scanner outpost test" },
				{ GameID::GetSpaceship.id(), "TESObjectREFR::GetSpaceship" },
				{ GameID::OpenableDoor.id(), "workshop openable door test" },
				{ GameID::GetOpenState.id(), "TESObjectREFR open state" },
				{ GameID::EditForm.id(), "workshop edit form lookup" },
				{ GameID::PackInGroup.id(), "workshop pack-in group" },
				{ GameID::PickUpdate.id(), "workshop pick update" },
				{ GameID::kEditForm.function.id(), GameID::kEditForm.name },
				{ GameID::SingleWorkshopItemVtable.id(), "SingleWorkshopItem vtable" },
				{ GameID::PackinWorkshopItemVtable.id(), "PackinWorkshopItem vtable" },
				{ GameID::DecoratedHabWorkshopItemVtable.id(), "DecoratedHabWorkshopItem vtable" },
				{ GameID::SetOpen.id(), "Papyrus ObjectReference.SetOpen" },
				{ GameID::IsWorkshopItem.id(), "is workshop item" },
				{ GameID::InItemTable.id(), "in workshop item table" },
				{ GameID::SnapState.id(), "workshop snap state" },
				{ GameID::SnapBehaviorQuery.id(), "workshop snap behaviour query" },
				{ GameID::SnapBehavior.id(), "workshop snap behaviour" },
				{ GameID::SnapTemplate.id(), "snap template" },
				{ GameID::kMenuActions.function.id(), GameID::kMenuActions.name },
				{ GameID::kMenuLabel.function.id(), GameID::kMenuLabel.name },
				{ GameID::MenuActionFlags.id(), "workshop menu action flags" },
				{ GameID::kMenuFlagsA.function.id(), GameID::kMenuFlagsA.name },
				{ GameID::kMenuFlagsB.function.id(), GameID::kMenuFlagsB.name },
				{ GameID::MenuActionHandler.id(), "workshop menu action handler" },
				{ GameID::kActionCall.function.id(), GameID::kActionCall.name },
				{ GameID::kActionSinkJump.function.id(), GameID::kActionSinkJump.name },
				{ GameID::AdvanceMenus.id(), "advance menus" },
				{ GameID::kAdvanceMenusA.function.id(), GameID::kAdvanceMenusA.name },
				{ GameID::PickHandle.id(), "workshop pick handle" },
				{ GameID::CurrentItem.id(), "workshop current item" },
				{ GameID::EngineData.id(), "workshop engine data" },
				{ GameID::SetDisabledFlag.id(), "TESObjectREFR disabled flag" },
				{ GameID::SaveLoadManager.id(), "BGSSaveLoadManager singleton" },
				{ GameID::SaveAllowed.id(), "save allowed test" },
				{ GameID::StateIdleVtable.id(), "workshop idle state vtable" },
				{ GameID::StateInspectVtable.id(), "workshop inspect state vtable" },
				{ GameID::ItemPlacedSource.id(), "workshop item placed event source" },
				{ GameID::ItemPlacedSourceVtable.id(), "workshop item placed event source vtable" },
				{ GameID::ItemRemovedSource.id(), "workshop item removed event source" },
				{ GameID::ItemRemovedSourceVtable.id(), "workshop item removed event source vtable" },
				{ GameID::ItemMovedSource.id(), "workshop item moved event source" },
				{ GameID::ItemMovedSourceVtable.id(), "workshop item moved event source vtable" },
				{ GameID::RemoveItem.id(), "workshop remove item" },
				{ RE::ID::BSTEventSource::RegisterSink.id(), "BSTEventSource::RegisterSink" },
				{ GameID::WorkshopService.id(), "workshop engine service" },
				{ GameID::MoveTo.id(), "TESObjectREFR MoveTo" },
				{ RE::VTABLE::MenuControls[0].id(), "MenuControls vtable" },
				{ RE::ID::MenuControls::PerformInputProcessing.id(), "MenuControls input processing" },
				{ GameID::HUDNotificationSource.id(), "HUD notification event source" },
				{ RE::ID::BSTEventSource::Notify.id(), "BSTEventSource::Notify" },
				{ RE::ID::BSScaleformManager::Singleton.id(), "BSScaleformManager singleton" },
				{ RE::ID::BSScaleformManager::Translate.id(), "BSScaleformManager translate" },
				// The menus' movies (MenuButton).
				{ RE::ID::UI::Singleton.id(), "UI singleton" },
				{ RE::ID::UI::IsMenuOpen.id(), "UI::IsMenuOpen" },
				{ RE::ID::BSStringPool::GetEntry.id(), "BSStringPool::GetEntry" },
				{ RE::ID::BSStringPool::Entry::Release.id(), "BSStringPool::Entry::Release" },
				{ RE::ID::BSStringPool::BucketTable::GetSingleton.id(), "BSStringPool::BucketTable::GetSingleton" },
			};
			bool all = true;
			for (const auto& need : needs) {
				if (!IsPresent(need.id)) {
					REX::ERROR("Address Library ID {} ({}) is not available for this game version", need.id, need.name);
					missing += std::format("{}ID {} ({})", missing.empty() ? "" : ", ", need.id, need.name);
					all = false;
				}
			}
			return all;
		}();
		if (a_missing) {
			*a_missing = missing;
		}
		return ok;
	}
}
