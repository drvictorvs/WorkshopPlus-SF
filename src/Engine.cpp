#include "Engine.h"

#include "AddressCheck.h"
#include "GameIDs.h"

// GetAsyncKeyState (user32), imported the way CommonLib imports its Windows functions.
REX_W32_IMPORT(std::int16_t, GetAsyncKeyState, std::int32_t);

namespace WSA::Engine
{
	namespace
	{
		using namespace GameID;
		using namespace GameID::Offset;

		template <class T>
		T& At(const void* a_base, std::size_t a_offset)
		{
			return *reinterpret_cast<T*>(reinterpret_cast<std::uintptr_t>(a_base) + a_offset);
		}

		// The cell and worldspace to place something into, from a reference that is there. As the
		// console does: an interior passes its cell and no worldspace; outside, only the worldspace.
		struct Where
		{
			void* cell{ nullptr };
			void* worldSpace{ nullptr };
		};

		// Facing the same way as a_ref, upright (only its yaw).
		Vec3 Upright(const RE::TESObjectREFR* a_ref)
		{
			return { 0.0F, 0.0F, Angle(a_ref).z };
		}

		Where WhereIs(const RE::TESObjectREFR* a_ref)
		{
			Where w;
			w.cell = ParentCell(a_ref);
			if (w.cell && !IsInterior(w.cell)) {
				w.worldSpace = At<void*>(w.cell, CellWorldSpace);
			}
			return w;
		}
	}

	void RefPtr::reset() noexcept
	{
		if (_ref) {
			static REL::Relocation<std::uint64_t (*)(const RE::TESObjectREFR*)> decRef{ TESForm_DecRefCount };
			decRef(_ref);
			_ref = nullptr;
		}
	}

	RE::TESObjectREFR* GetPlayer()
	{
		static REL::Relocation<RE::TESObjectREFR**> player{ PlayerSingleton };
		return *player;
	}

	std::uint32_t InvalidHandle()
	{
		static REL::Relocation<std::uint32_t*> value{ InvalidRefHandle };
		return *value;
	}

	RefPtr FromHandle(std::uint32_t a_handle)
	{
		if (a_handle == 0 || a_handle == InvalidHandle()) {
			return {};
		}
		static REL::Relocation<void* (*)(RE::TESObjectREFR**, const std::uint32_t*)> getSmartPointer{ GetSmartPointer };
		RE::TESObjectREFR* ref = nullptr;
		getSmartPointer(&ref, &a_handle);
		return RefPtr(ref);
	}

	RE::TESForm* LookupForm(std::uint32_t a_formID)
	{
		static REL::Relocation<RE::TESForm* (*)(std::uint32_t)> lookup{ LookupByID };
		return lookup(a_formID);
	}

	std::uint32_t FormID(const void* a_form) { return At<std::uint32_t>(a_form, Offset::FormID); }
	std::uint8_t  FormType(const void* a_form) { return At<std::uint8_t>(a_form, Offset::FormType); }
	RE::TESForm*  BaseObject(const RE::TESObjectREFR* a_ref) { return At<RE::TESForm*>(a_ref, RefBaseObject); }
	Vec3          Position(const RE::TESObjectREFR* a_ref) { return At<Vec3>(a_ref, RefPosition); }
	Vec3          Angle(const RE::TESObjectREFR* a_ref) { return At<Vec3>(a_ref, RefAngle); }
	void*         ParentCell(const RE::TESObjectREFR* a_ref) { return At<void*>(a_ref, RefParentCell); }
	bool          IsInterior(const void* a_cell) { return (At<std::uint8_t>(a_cell, CellFlags) & 1) != 0; }

	bool HasKeyword(const RE::TESObjectREFR* a_ref, std::uint32_t a_keyword)
	{
		auto* const keyword = LookupForm(a_keyword);
		if (!keyword) {
			return false;
		}
		static REL::Relocation<bool (*)(const RE::TESObjectREFR*, const void*)> hasKeyword{ GameID::HasKeyword };
		return hasKeyword(a_ref, keyword);
	}

	bool HasWorkshopKeyword(const RE::TESObjectREFR* a_ref)
	{
		static REL::Relocation<void**> keyword{ WorkshopKeyword };
		if (!*keyword) {
			return false;
		}
		static REL::Relocation<bool (*)(const RE::TESObjectREFR*, const void*)> hasKeyword{ GameID::HasKeyword };
		return hasKeyword(a_ref, *keyword);
	}

	bool IsDeleted(const RE::TESObjectREFR* a_ref) { return ((At<std::uint32_t>(a_ref, FormFlags) >> 5) & 1) != 0; }
	bool IsDisabled(const RE::TESObjectREFR* a_ref) { return (At<std::uint16_t>(a_ref, InGameFlags) & 1) != 0; }

	namespace
	{
		void* FindExtra(const RE::TESObjectREFR* a_ref, std::uint8_t a_type)
		{
			auto* const extra = At<void*>(a_ref, RefExtraData);
			if (!extra) {
				return nullptr;
			}
			static REL::Relocation<void* (*)(void*, std::uint8_t)> getExtra{ GetExtraData };
			return getExtra(extra, a_type);
		}
	}

	bool HasExtra(const RE::TESObjectREFR* a_ref, std::uint8_t a_type)
	{
		return FindExtra(a_ref, a_type) != nullptr;
	}

	bool IsLoadDoor(const RE::TESObjectREFR* a_ref)
	{
		auto* const teleport = FindExtra(a_ref, kExtraTeleport);
		return teleport && At<void*>(teleport, TeleportData) != nullptr;
	}

	std::string ShipTestInfo(const RE::TESObjectREFR* a_ref)
	{
		auto* const cell = a_ref ? ParentCell(a_ref) : nullptr;
		if (!cell) {
			return "no parent cell";
		}
		const auto  flags = At<std::uint8_t>(cell, 0x48);
		const auto* data = At<const std::byte*>(cell, 0x58);
		return std::format("cell {:08X}, interior {}, data {}, type {}", FormID(reinterpret_cast<const RE::TESForm*>(cell)), flags & 1,
			data ? "yes" : "no", data ? std::to_string(static_cast<int>(*reinterpret_cast<const std::uint8_t*>(data + 0x68))) : "-");
	}

	namespace
	{
		// Names for the extra data types seen on workshop objects (CommonLibSF's numbering), for the log.
		const char* ExtraTypeName(std::uint8_t a_type)
		{
			switch (a_type) {
			case 0x0E: return "StartingPosition";
			case 0x10: return "AnimGraphManager";
			case 0x29: return "Teleport";
			case 0x3D: return "LastFinishedSequence";
			case 0x45: return "StartingWorldOrCell";
			case 0x4C: return "LinkedRef";
			case 0x4D: return "LinkedRefChildren";
			case 0x80: return "AliasInstanceArray";
			case 0x84: return "PromotedRef";
			case 0x96: return "TextDisplayData";
			case 0x9C: return "Flags";
			case 0xB4: return "OriginalBaseObject";
			case 0xB5: return "MaterialSwap";
			case 0xBC: return "Workshop";
			case 0xBF: return "ActorValueStorage";
			case 0xD0: return "FurnitureEntryData";
			case 0xD4: return "SourcePackIn";
			case 0xDA: return "GroupedPackin";
			case 0xDD: return "BlueprintPartOriginData";
			case 0xF5: return "ExternalEmittanceData";
			case 0xF7: return "ShipBlueprintSnapData";
			default: return nullptr;
			}
		}
	}

	std::string ExtraTypes(const RE::TESObjectREFR* a_ref)
	{
		// ref+0xC8: the extra data; its first entry at +8; entries: next at +8, type at +0x12.
		auto* const list = a_ref ? At<const std::byte*>(a_ref, RefExtraData) : nullptr;
		std::string out;
		const auto* entry = list ? *reinterpret_cast<const std::byte* const*>(list + 8) : nullptr;
		for (int i = 0; entry && i < 128; ++i) {
			const auto  type = *reinterpret_cast<const std::uint8_t*>(entry + 0x12);
			const auto* name = ExtraTypeName(type);
			out += std::format("{}{:#04x}{}{}", out.empty() ? "" : " ", type, name ? " " : "", name ? name : "");
			entry = *reinterpret_cast<const std::byte* const*>(entry + 8);
		}
		return out.empty() ? "none" : out;
	}

	void Notify(const char* a_text)
	{
		// The event Debug.Notification (ID 117311) sends: { text, sound (empty), 1 }.
		struct NotificationData
		{
			RE::BSFixedString text;
			RE::BSFixedString sound;
			std::uint16_t     flags{ 1 };
		};
		static REL::Relocation<void* (*)()> getSource{ HUDNotificationSource };
		auto* const source = static_cast<RE::BSTEventSource<NotificationData>*>(getSource());
		if (source) {
			source->Notify(NotificationData{ RE::BSFixedString(a_text), RE::BSFixedString(), 1 });
		}
	}

	const char* FormTypeName(std::uint8_t a_type)
	{
		switch (a_type) {
		case GameID::FormType::Activator: return "activator";
		case GameID::FormType::TalkingActivator: return "talking activator";
		case GameID::FormType::Ingredient: return "ingredient";
		case GameID::FormType::StaticCollection: return "static collection";
		case GameID::FormType::Flora: return "flora";
		case GameID::FormType::Key: return "key";
		case GameID::FormType::Note: return "note";
		case GameID::FormType::Armor: return "armor";
		case GameID::FormType::Book: return "book";
		case GameID::FormType::Container: return "container";
		case GameID::FormType::Door: return "door";
		case GameID::FormType::Light: return "light";
		case GameID::FormType::Misc: return "misc";
		case GameID::FormType::Static: return "static";
		case GameID::FormType::PackIn: return "pack-in";
		case GameID::FormType::MovableStatic: return "movable static";
		case GameID::FormType::Furniture: return "furniture";
		case GameID::FormType::Weapon: return "weapon";
		case GameID::FormType::Ammo: return "ammo";
		case GameID::FormType::Ingestible: return "ingestible";
		case GameID::FormType::Terminal: return "terminal";
		case GameID::FormType::GenericBaseForm: return "generic base form";
		default: return "";
		}
	}

	bool InShip(RE::TESObjectREFR* a_ref)
	{
		static REL::Relocation<RE::TESObjectREFR* (*)(RE::TESObjectREFR*, bool)> getSpaceship{ GameID::GetSpaceship };
		return a_ref && getSpaceship(a_ref, true) != nullptr;
	}

	namespace
	{
		std::string TranslateNow(std::string_view a_text);
	}

	std::string Translate(std::string_view a_text)
	{
		if (a_text.size() < 2 || a_text.front() != '$') {
			return std::string(a_text);
		}
		// Each key is looked up once: the menus call this every frame, and the game's text doesn't
		// change during a session.
		static std::mutex                                   lock;
		static std::unordered_map<std::string, std::string> cache;
		std::scoped_lock                                    guard(lock);
		const std::string                                   key(a_text);
		if (const auto it = cache.find(key); it != cache.end()) {
			return it->second;
		}
		auto translated = TranslateNow(a_text);
		if (translated != key) {
			cache.emplace(key, translated);  // not cached until the translator is up
		}
		return translated;
	}

	namespace
	{
	std::string TranslateNow(std::string_view a_text)
	{
		auto* const manager = RE::BSScaleformManager::GetSingleton();
		if (!manager || !manager->GetTranslator()) {
			return std::string(a_text);
		}
		// Keys are ASCII.
		std::wstring key(a_text.begin(), a_text.end());
		const auto   translated = manager->Translate(key.c_str());
		const auto*  wide = translated.data();
		if (!wide || !*wide) {
			return std::string(a_text);
		}
		// UTF-16 to UTF-8.
		std::string out;
		for (const wchar_t* p = wide; *p; ++p) {
			std::uint32_t c = static_cast<std::uint16_t>(*p);
			if (c >= 0xD800 && c <= 0xDBFF && p[1] >= 0xDC00 && p[1] <= 0xDFFF) {
				c = 0x10000 + ((c - 0xD800) << 10) + (static_cast<std::uint16_t>(p[1]) - 0xDC00);
				++p;
			}
			if (c < 0x80) {
				out += static_cast<char>(c);
			} else if (c < 0x800) {
				out += static_cast<char>(0xC0 | (c >> 6));
				out += static_cast<char>(0x80 | (c & 0x3F));
			} else if (c < 0x10000) {
				out += static_cast<char>(0xE0 | (c >> 12));
				out += static_cast<char>(0x80 | ((c >> 6) & 0x3F));
				out += static_cast<char>(0x80 | (c & 0x3F));
			} else {
				out += static_cast<char>(0xF0 | (c >> 18));
				out += static_cast<char>(0x80 | ((c >> 12) & 0x3F));
				out += static_cast<char>(0x80 | ((c >> 6) & 0x3F));
				out += static_cast<char>(0x80 | (c & 0x3F));
			}
		}
		return out;
	}
	}

	std::string KeyName(std::uint32_t a_key)
	{
		if ((a_key >= '0' && a_key <= '9') || (a_key >= 'A' && a_key <= 'Z')) {
			return std::string(1, static_cast<char>(a_key));
		}
		if (a_key >= 0x70 && a_key <= 0x87) {
			return std::format("F{}", a_key - 0x70 + 1);
		}
		if (a_key >= 0x60 && a_key <= 0x69) {
			return std::format("Num {}", a_key - 0x60);
		}
		switch (a_key) {
		case 0x10:
		case 0xA0:
		case 0xA1:
			return "Shift";
		case 0x11:
		case 0xA2:
		case 0xA3:
			return "Ctrl";
		case 0x12:
		case 0xA4:
		case 0xA5:
			return "Alt";
		case 0x09:
			return "Tab";
		case 0x20:
			return "Space";
		case 0x2D:
			return "Insert";
		case 0x2E:
			return "Delete";
		case 0x24:
			return "Home";
		case 0x23:
			return "End";
		case 0x21:
			return "Page Up";
		case 0x22:
			return "Page Down";
		default:
			return std::format("key {:#04X}", a_key);
		}
	}

	bool KeyHeld(std::uint32_t a_key)
	{
		return a_key != 0 && a_key < 0x100 && (W32_IMPL_GetAsyncKeyState(static_cast<std::int32_t>(a_key)) & 0x8000) != 0;
	}

	RE::TESObjectREFR* OwningWorkshop(const RE::TESObjectREFR* a_ref)
	{
		static REL::Relocation<void**> keyword{ WorkshopItemKeyword };
		auto* const                    extra = At<void*>(a_ref, RefExtraData);
		if (!extra || !*keyword) {
			return nullptr;
		}
		static REL::Relocation<RE::TESObjectREFR* (*)(void*, const void*, bool)> getLinkedRef{ GetLinkedRef };
		return getLinkedRef(extra, *keyword, false);
	}

	void SetOwningWorkshop(RE::TESObjectREFR* a_ref, RE::TESObjectREFR* a_workshop)
	{
		static REL::Relocation<void**> keyword{ WorkshopItemKeyword };
		if (!*keyword) {
			return;
		}
		static REL::Relocation<void (*)(RE::TESObjectREFR*, RE::TESObjectREFR*, void*, bool)> setLinkedRef{ GameID::SetLinkedRef };
		setLinkedRef(a_ref, a_workshop, *keyword, true);
	}

	RE::TESObjectREFR* LinkedRef(const RE::TESObjectREFR* a_ref, std::uint32_t a_keyword)
	{
		auto* const extra = At<void*>(a_ref, RefExtraData);
		auto* const keyword = LookupForm(a_keyword);
		if (!extra || !keyword) {
			return nullptr;
		}
		static REL::Relocation<RE::TESObjectREFR* (*)(void*, const void*, bool)> getLinkedRef{ GetLinkedRef };
		return getLinkedRef(extra, keyword, false);
	}

	void SetLinkedRef(RE::TESObjectREFR* a_ref, RE::TESObjectREFR* a_target, std::uint32_t a_keyword)
	{
		auto* const keyword = LookupForm(a_keyword);
		if (!keyword) {
			return;
		}
		static REL::Relocation<void (*)(RE::TESObjectREFR*, RE::TESObjectREFR*, void*, bool)> setLinkedRef{ GameID::SetLinkedRef };
		setLinkedRef(a_ref, a_target, keyword, true);
	}

	std::vector<std::uint32_t> LinkedChildren(const RE::TESObjectREFR* a_ref, std::uint32_t a_keyword)
	{
		std::vector<std::uint32_t> handles;
		auto* const                keyword = LookupForm(a_keyword);
		auto* const                children = FindExtra(a_ref, kExtraLinkedChildren);
		if (!keyword || !children) {
			return handles;
		}
		const auto count = At<std::uint32_t>(children, 0x18);
		const auto inlineFlag = At<std::int32_t>(children, 0x20);
		const auto* entries = inlineFlag < 0 ? reinterpret_cast<const std::byte*>(children) + 0x28 :
		                                       At<const std::byte*>(children, 0x28);
		if (!entries || count > 4096) {
			return handles;
		}
		for (std::uint32_t i = 0; i < count; ++i) {
			const auto* entry = entries + i * 0x10;
			if (*reinterpret_cast<void* const*>(entry + 8) == keyword) {
				handles.push_back(*reinterpret_cast<const std::uint32_t*>(entry));
			}
		}
		return handles;
	}

	std::string DisplayName(RE::TESObjectREFR* a_ref)
	{
		using func_t = const char* (*)(RE::TESObjectREFR*);
		const auto  name = (*reinterpret_cast<func_t**>(a_ref))[kDisplayNameSlot](a_ref);
		return name ? name : "";
	}

	std::string LocationName(RE::TESObjectREFR* a_ref)
	{
		// Optional: without these IDs the plugin works, with no place names.
		static const bool available = Address::IsPresent(RE::ID::TESObjectREFR::GetCurrentLocation.id()) &&
		                              Address::IsPresent(RE::ID::RTDynamicCast.id()) && Address::IsPresent(RE::TESForm::RTTI.id()) &&
		                              Address::IsPresent(RE::TESFullName::RTTI.id());
		if (!available || !a_ref) {
			return {};
		}
		auto* const location = a_ref->GetCurrentLocation();
		if (!location) {
			return {};
		}
		auto* const full = starfield_cast<RE::TESFullName*>(static_cast<RE::TESForm*>(location));
		const char* const name = full ? full->GetFullName() : nullptr;
		return name ? std::string(name) : std::string{};
	}

	const void* Space(const RE::TESObjectREFR* a_ref)
	{
		if (!a_ref) {
			return nullptr;
		}
		const auto [cell, worldSpace] = WhereIs(a_ref);
		return worldSpace ? worldSpace : cell;
	}

	std::vector<RE::TESObjectREFR*> WorkshopsInCell(void* a_cell)
	{
		std::vector<RE::TESObjectREFR*> found;
		// The cell's loaded references and their lock, as OSF's CommonLibSF fork lays them out (re-anchored
		// on 1.16.244 against the engine's own walker: array at +0x80, lock at +0x118); the read lock is
		// the one More Informative Console uses.
		static const bool available = Address::IsPresent(RE::ID::BSReadWriteLock::LockRead.id()) &&
		                              Address::IsPresent(RE::ID::BSReadWriteLock::UnlockRead.id());
		if (!available || !a_cell) {
			return found;
		}
		static_cast<const RE::TESObjectCELL*>(a_cell)->ForEachReference([&](const RE::NiPointer<RE::TESObjectREFR>& a_ref) {
			auto* const ref = a_ref.get();
			auto* const base = ref ? BaseObject(ref) : nullptr;
			if (base && FormType(base) == GameID::FormType::Activator && !IsDeleted(ref) && !IsDisabled(ref) && HasWorkshopKeyword(ref)) {
				found.push_back(ref);
			}
			return found.size() < 64 ? RE::BSContainer::ForEachResult::kContinue : RE::BSContainer::ForEachResult::kStop;
		});
		return found;
	}

	bool InInterior(const RE::TESObjectREFR* a_ref)
	{
		auto* const cell = a_ref ? ParentCell(a_ref) : nullptr;
		return cell && IsInterior(cell);
	}

	float Distance(const Vec3& a_a, const Vec3& a_b)
	{
		const float dx = a_a.x - a_b.x;
		const float dy = a_a.y - a_b.y;
		const float dz = a_a.z - a_b.z;
		return std::sqrt(dx * dx + dy * dy + dz * dz);
	}

	void MoveTo(RE::TESObjectREFR* a_ref, const Vec3& a_position, const Vec3& a_angle)
	{
		const auto [cell, worldSpace] = WhereIs(a_ref);
		if (!cell) {
			return;
		}
		const auto handle = InvalidHandle();
		using func_t = void (*)(RE::TESObjectREFR*, const std::uint32_t*, void*, void*, const Vec3*, const Vec3*);
		static REL::Relocation<func_t> moveTo{ GameID::MoveTo };
		moveTo(a_ref, &handle, cell, worldSpace, &a_position, &a_angle);
	}

	void RebuildItemTable(RE::TESObjectREFR* a_workshop)
	{
		static REL::Relocation<std::uint32_t*> builtFor{ ItemTableWorkshopHandle };
		static REL::Relocation<void*>          table{ ItemTable };
		static REL::Relocation<void (*)(void*, RE::TESObjectREFR*, std::uint32_t, void*)> build{ BuildItemTable };
		*builtFor = InvalidHandle();  // the table rebuilds only for a different workshop
		build(table.get(), a_workshop, 1, nullptr);
	}

	RE::TESObjectREFR* WorkshopInUse()
	{
		static REL::Relocation<std::uintptr_t> data{ GameID::EngineData };
		return *reinterpret_cast<RE::TESObjectREFR**>(data.address() + GameID::Offset::EngineWorkshop);
	}

	bool RequestAutosave()
	{
		static REL::Relocation<void**>                   singleton{ GameID::SaveLoadManager };
		static REL::Relocation<bool (*)(void*, bool)>   allowed{ GameID::SaveAllowed };
		auto* const                                       manager = *singleton;
		if (!manager || !allowed(manager, false)) {
			return false;
		}
		At<std::uint32_t>(manager, GameID::Offset::SaveRequestKind) = GameID::kSaveRequestAutosave;
		At<std::uint32_t>(manager, GameID::Offset::SaveQueuedTasks) |= GameID::kSaveTaskAutosave;
		return true;
	}

	void Remove(RE::TESObjectREFR* a_ref)
	{
		if (!a_ref || IsDeleted(a_ref)) {
			return;
		}
		static REL::Relocation<void (*)(RE::TESObjectREFR*, bool)> setDisabled{ GameID::SetDisabledFlag };
		setDisabled(a_ref, true);
		a_ref->SetDelete(true);
	}

	RE::TESObjectREFR* LiveOwningWorkshop(const RE::TESObjectREFR* a_ref)
	{
		auto* const owner = OwningWorkshop(a_ref);
		return owner && !IsDeleted(owner) ? owner : nullptr;
	}

	std::uint32_t PlaceAt(RE::TESForm* a_base, const RE::TESObjectREFR* a_at)
	{
		static REL::Relocation<void**> dataHandler{ DataHandlerSingleton };
		static REL::Relocation<void*>  newRefrVtable{ NewRefrDataVtable };
		if (!*dataHandler || !a_base || !a_at) {
			return InvalidHandle();
		}

		// NEW_REFR_DATA, filled as the console fills it (everything else zero).
		alignas(16) std::array<std::byte, NewRefrSize> data{};
		const auto [cell, worldSpace] = WhereIs(a_at);
		At<void*>(data.data(), 0) = newRefrVtable.get();
		At<Vec3>(data.data(), NewRefrPosition) = Position(a_at);
		At<Vec3>(data.data(), NewRefrAngle) = Upright(a_at);
		At<float>(data.data(), NewRefrScale) = 1.0F;
		At<RE::TESForm*>(data.data(), NewRefrObject) = a_base;
		At<void*>(data.data(), NewRefrCell) = worldSpace ? nullptr : cell;
		At<void*>(data.data(), NewRefrWorldSpace) = worldSpace;
		At<std::uint8_t>(data.data(), NewRefrFlagA) = 1;
		At<std::uint8_t>(data.data(), NewRefrFlagB) = 1;
		At<std::uint32_t>(data.data(), NewRefrFlagC) = 1;

		static REL::Relocation<std::uint32_t* (*)(void*, std::uint32_t*, void*)> create{ CreateReference };
		std::uint32_t handle = InvalidHandle();
		create(*dataHandler, &handle, data.data());
		return handle;
	}
}
