#pragma once

// Thin wrappers around the engine functions in GameIDs.h. Game thread only.
namespace WSA::Engine
{
	struct Vec3
	{
		float x{ 0.0F };
		float y{ 0.0F };
		float z{ 0.0F };
	};
	static_assert(sizeof(Vec3) == 12);

	// Owning pointer to a reference: holds one reference count, released with TESForm::DecRefCount.
	class RefPtr
	{
	public:
		RefPtr() = default;
		explicit RefPtr(RE::TESObjectREFR* a_ref) noexcept :
			_ref(a_ref) {}
		RefPtr(const RefPtr&) = delete;
		RefPtr& operator=(const RefPtr&) = delete;
		RefPtr(RefPtr&& a_rhs) noexcept :
			_ref(std::exchange(a_rhs._ref, nullptr)) {}
		RefPtr& operator=(RefPtr&& a_rhs) noexcept
		{
			if (this != &a_rhs) {
				reset();
				_ref = std::exchange(a_rhs._ref, nullptr);
			}
			return *this;
		}
		~RefPtr() { reset(); }

		void                             reset() noexcept;
		[[nodiscard]] RE::TESObjectREFR* get() const noexcept { return _ref; }
		[[nodiscard]] explicit           operator bool() const noexcept { return _ref != nullptr; }

	private:
		RE::TESObjectREFR* _ref{ nullptr };
	};

	RE::TESObjectREFR* GetPlayer();
	std::uint32_t      InvalidHandle();

	// The live reference for a handle, or empty.
	RefPtr FromHandle(std::uint32_t a_handle);

	RE::TESForm*  LookupForm(std::uint32_t a_formID);
	std::uint32_t FormID(const void* a_form);
	std::uint8_t  FormType(const void* a_form);
	RE::TESForm*  BaseObject(const RE::TESObjectREFR* a_ref);
	Vec3          Position(const RE::TESObjectREFR* a_ref);
	Vec3          Angle(const RE::TESObjectREFR* a_ref);
	void*         ParentCell(const RE::TESObjectREFR* a_ref);
	bool          IsInterior(const void* a_cell);

	// Whether the reference has the Workshop keyword (what workshop mode requires).
	bool HasWorkshopKeyword(const RE::TESObjectREFR* a_ref);

	// Whether the reference (or its base) has a keyword (form ID).
	bool HasKeyword(const RE::TESObjectREFR* a_ref, std::uint32_t a_keyword);

	bool IsDeleted(const RE::TESObjectREFR* a_ref);
	bool IsDisabled(const RE::TESObjectREFR* a_ref);
	bool HasExtra(const RE::TESObjectREFR* a_ref, std::uint8_t a_type);

	// Whether a door leads to another place (has a linked teleport), as the pick filter decides it.
	bool IsLoadDoor(const RE::TESObjectREFR* a_ref);

	// Whether the reference is inside a spaceship.
	bool InShip(RE::TESObjectREFR* a_ref);

	// What the game's ship test (119881) reads, for the log: the parent cell, its interior flag
	// (+0x48 bit 0) and the type byte of its data at +0x58 (+0x68: 1 or 5 = ship).
	std::string ShipTestInfo(const RE::TESObjectREFR* a_ref);

	// The types of the extra data a reference carries, for the log ("0x0B 0x4D ...").
	std::string ExtraTypes(const RE::TESObjectREFR* a_ref);

	// Whether the key (a Windows virtual-key code, below 0x100) is held now. False for 0.
	bool KeyHeld(std::uint32_t a_key);

	// The game's translation of a menu text key ("$DECORATE" -> "DECORATE", in the game's language,
	// from interface/translate_<language>.txt), as UTF-8. Text that doesn't start with '$', or a key the
	// game doesn't have, comes back as it is.
	std::string Translate(std::string_view a_text);

	// Shows a HUD notification, as Papyrus Debug.Notification does.
	void Notify(const char* a_text);

	// A short name for a form type, for the log ("static", "pack-in"), or "" for others.
	const char* FormTypeName(std::uint8_t a_type);

	// A short name for a Windows virtual-key code ("J", "F5", "Shift"), for labels.
	std::string KeyName(std::uint32_t a_key);

	// The workshop a reference belongs to (linked under WorkshopItemKeyword), or null.
	RE::TESObjectREFR* OwningWorkshop(const RE::TESObjectREFR* a_ref);

	// Links a_ref to a_workshop under WorkshopItemKeyword (null unlinks), as the game does for the
	// items you build.
	void SetOwningWorkshop(RE::TESObjectREFR* a_ref, RE::TESObjectREFR* a_workshop);

	// Rebuilds workshop mode's item table for a_workshop (its WorkshopItemKeyword children).
	void RebuildItemTable(RE::TESObjectREFR* a_workshop);

	// The reference linked from a_ref with a keyword (form ID), or null; and setting it (null unlinks).
	RE::TESObjectREFR* LinkedRef(const RE::TESObjectREFR* a_ref, std::uint32_t a_keyword);
	void               SetLinkedRef(RE::TESObjectREFR* a_ref, RE::TESObjectREFR* a_target, std::uint32_t a_keyword);

	// Handles of the references linked to a_ref with a keyword (form ID).
	std::vector<std::uint32_t> LinkedChildren(const RE::TESObjectREFR* a_ref, std::uint32_t a_keyword);

	// The name shown in game (may be empty).
	std::string DisplayName(RE::TESObjectREFR* a_ref);

	// The name of the location the reference is in (TESObjectREFR::GetCurrentLocation, as More
	// Informative Console's Location line reads it), or empty.
	std::string LocationName(RE::TESObjectREFR* a_ref);

	// Where a reference is, to compare two: its cell inside, its worldspace outside. Null if unknown.
	const void* Space(const RE::TESObjectREFR* a_ref);

	// The workshops among a loaded cell's references: activators with the Workshop keyword (what
	// workshop mode requires), not deleted or disabled. Empty if the cell can't be read (IDs missing).
	std::vector<RE::TESObjectREFR*> WorkshopsInCell(void* a_cell);

	// Whether its cell is an interior (false if it has none).
	bool InInterior(const RE::TESObjectREFR* a_ref);

	// The distance between two positions, in meters (Starfield's unit).
	float Distance(const Vec3& a_a, const Vec3& a_b);

	// Moves a reference to a position and angle in the cell or worldspace where it is.
	void MoveTo(RE::TESObjectREFR* a_ref, const Vec3& a_position, const Vec3& a_angle);

	// The workshop in use in workshop mode, or null.
	RE::TESObjectREFR* WorkshopInUse();

	// Queues an autosave the way the game does; false if the game doesn't allow saving right now.
	bool RequestAutosave();

	// Disables a reference and marks it deleted (as Papyrus Delete does, without its removal task).
	void Remove(RE::TESObjectREFR* a_ref);

	// The workshop a reference is linked to as an item, unless that workshop was removed.
	RE::TESObjectREFR* LiveOwningWorkshop(const RE::TESObjectREFR* a_ref);

	// Creates a reference to a_base at a_at's position, facing its way (upright), in its cell (what the console's
	// placement commands do). Returns its handle, or the invalid handle.
	std::uint32_t PlaceAt(RE::TESForm* a_base, const RE::TESObjectREFR* a_at);
}
