#pragma once

// Address Library IDs and engine layouts for Starfield 1.16.244, found for this mod (static analysis of
// the 1.16.244 executable; see the comments for where each one comes from). Each ID is checked by
// AddressCheck before the plugin patches anything.
namespace WSA::GameID
{
	// ---- The hand scanner's workshop lookup ------------------------------------------------------

	// bool (TESObjectREFR** a_workshop, bool a_flag, std::uint8_t* a_status, std::uint32_t a_handle).
	// What the scanner (MonocleMenu) asks before it shows or acts on its outpost/build button: the
	// workshop to open here (the player's ship or home, an outpost), or none when an outpost beacon
	// can be placed here. False when neither: *a_status then says why (1 area restricted, 2 missing
	// skill, 3 maximum outposts, 4 location, 5 in a vehicle; the messages MonocleMenu shows).
	inline constexpr REL::ID ScannerWorkshopLookup{ 73738 };

	// The five calls to it (E8 rel32). The plugin replaces each with a call to its own function, after
	// checking that the five bytes there still call ScannerWorkshopLookup.
	struct CallSite
	{
		REL::ID     function;
		std::size_t offset;
		const char* name;
	};
	// Decide whether the button is available (they publish the result to the scanner UI).
	inline constexpr CallSite kAvailabilityA{ REL::ID(90526), 0x7B, "scanner UI update A" };
	inline constexpr CallSite kAvailabilityB{ REL::ID(90545), 0x36, "scanner UI update B" };
	inline constexpr CallSite kAvailabilityC{ REL::ID(86123), 0x232, "scanner UI update C" };
	// The button press (MonocleMenu_Outpost): on failure it shows "Cannot place outpost: ..." and stops;
	// on success it records the request (flag ID 828189, workshop handle ID 828190).
	inline constexpr CallSite kButtonPressed{ REL::ID(91880), 0x2C, "outpost button" };
	// MonocleMenu's message handler, when the menu closes with a request recorded: on failure it plays
	// the cancel sound; with a workshop it starts workshop mode on it (StartWorkshop, below, with
	// false); with none it queues WorkshopEngine::PlaceOutpostEvent (outpost beacon placement).
	inline constexpr CallSite kScannerClosed{ REL::ID(91908), 0x1E6, "scanner closed" };

	inline constexpr std::uint8_t kStatusInVehicle = 5;

	// ---- Workshop mode ---------------------------------------------------------------------------

	// The scanner then calls ID 121371 (void (TESObjectREFR* workshop, bool)), which queues
	// WorkshopEngine::StartWorkshopEvent. The engine (WorkshopEngine::StateIdle, ID 121316) starts only
	// if the reference's base is an activator (form type 0x1E), the reference has the Workshop keyword
	// (below), and the player is inside its buildable area (area builder ID 73885): in an interior cell
	// (or a ship) the whole cell, unless the workshop has linked collision primitives; outside, a radius
	// or the location's outpost border around it. A workshop placed at the player passes all three.

	// ---- Forms -----------------------------------------------------------------------------------

	// BGSKeyword* (global; the "Workshop" default object's form: WorkshopKeyword, 00054BA7).
	inline constexpr REL::ID WorkshopKeyword{ 913255 };

	// bool (const TESObjectREFR*, const BGSKeyword*). Same ID as CommonLibSF's TESObjectREFR::HasKeyword.
	inline constexpr REL::ID HasKeyword{ 42794 };

	// TESForm* (std::uint32_t formID). Same ID as CommonLibSF's TESForm::LookupByID.
	inline constexpr REL::ID LookupByID{ 47401 };

	// ---- Creating and moving references ----------------------------------------------------------

	// TESDataHandler* (global pointer). Same ID as CommonLibSF's TESDataHandler::Singleton.
	inline constexpr REL::ID DataHandlerSingleton{ 937572 };

	// std::uint32_t* (TESDataHandler*, std::uint32_t* a_handleOut, NEW_REFR_DATA*). Creates a reference
	// and returns a_handleOut, holding its handle. What Papyrus PlaceAtMe (worker ID 118392) and the
	// console commands that place references use.
	inline constexpr REL::ID CreateReference{ 46570 };

	// NEW_REFR_DATA's vtable (RTTI .?AUNEW_REFR_DATA@@).
	inline constexpr REL::ID NewRefrDataVtable{ 396343 };

	// void (TESObjectREFR*, const ObjectRefHandle& target, TESObjectCELL*, TESWorldSpace*,
	//       const NiPoint3& position, const NiPoint3& angle). The engine's MoveTo (as in DropOverhaul-SF).
	inline constexpr REL::ID MoveTo{ 118176 };

	// NiPointer<TESObjectREFR>& (NiPointer<TESObjectREFR>& out, const ObjectRefHandle& in).
	// Same ID as CommonLibSF's BSPointerHandleManagerInterface::GetSmartPointer.
	inline constexpr REL::ID GetSmartPointer{ 35638 };

	// std::uint64_t TESForm::DecRefCount() const. Same ID as CommonLibSF's.
	inline constexpr REL::ID TESForm_DecRefCount{ 38742 };

	// PlayerCharacter* (global pointer).
	inline constexpr REL::ID PlayerSingleton{ 922868 };

	// std::uint32_t: the game's "no reference" handle value. Set at startup; read it at run time.
	inline constexpr REL::ID InvalidRefHandle{ 944496 };

	// ---- Layouts -------------------------------------------------------------------------------

	namespace Offset
	{
		// TESForm
		inline constexpr std::size_t FormID = 0x28;    // std::uint32_t
		inline constexpr std::size_t FormType = 0x2E;  // std::uint8_t; 0x1E = activator

		// TESObjectREFR (game code: the workshop area builder and MoveTo's callers)
		inline constexpr std::size_t RefAngle = 0x80;       // NiPoint3, radians
		inline constexpr std::size_t RefPosition = 0x8C;    // NiPoint3
		inline constexpr std::size_t RefBaseObject = 0x98;  // TESBoundObject*
		inline constexpr std::size_t RefParentCell = 0xB0;  // TESObjectCELL*

		// TESObjectCELL (game code; CommonLibSF's header is 8 bytes off for these)
		inline constexpr std::size_t CellFlags = 0x48;       // bit 0 = interior
		inline constexpr std::size_t CellWorldSpace = 0x110;  // TESWorldSpace*, for exterior cells

		// NEW_REFR_DATA, 0xA8 bytes, as a console command (ID 66341) fills it before CreateReference;
		// Papyrus PlaceAtMe fills the same fields.
		inline constexpr std::size_t NewRefrSize = 0xA8;
		inline constexpr std::size_t NewRefrPosition = 0x10;    // NiPoint3
		inline constexpr std::size_t NewRefrAngle = 0x1C;       // NiPoint3
		inline constexpr std::size_t NewRefrScale = 0x28;       // float, 1.0
		inline constexpr std::size_t NewRefrObject = 0x30;      // TESBoundObject* to place
		inline constexpr std::size_t NewRefrCell = 0x38;        // TESObjectCELL*: interiors only, else null
		inline constexpr std::size_t NewRefrWorldSpace = 0x40;  // TESWorldSpace*
		inline constexpr std::size_t NewRefrFlagA = 0x8C;       // u8 1
		inline constexpr std::size_t NewRefrFlagB = 0x8D;       // u8 1
		inline constexpr std::size_t NewRefrFlagC = 0x98;       // u32 1
	}

	inline constexpr std::uint8_t kFormTypeActivator = 0x1E;
}
