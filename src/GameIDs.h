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

	// std::uint8_t (bool a_flag). The scanner lookup's outpost test, made when it finds no workshop:
	// 0 when an outpost beacon may be placed where the player is, else the refusal status above.
	inline constexpr REL::ID OutpostStatus{ 73737 };

	// TESObjectREFR* (TESObjectREFR*, bool). The spaceship a reference is in, or null.
	inline constexpr REL::ID GetSpaceship{ 119881 };

	// Starfield.esm's outpost beacon activator (OutpostBeaconActivator): real outposts are made from it.
	inline constexpr std::uint32_t kOutpostBeaconActivator = 0x002C60E9;

	// ---- Workshop mode ---------------------------------------------------------------------------

	// The scanner then calls ID 121371 (void (TESObjectREFR* workshop, bool)), which queues
	// WorkshopEngine::StartWorkshopEvent. The engine (WorkshopEngine::StateIdle, ID 121316) starts only
	// if the reference's base is an activator (form type 0x1E), the reference has the Workshop keyword
	// (below), and the player is inside its buildable area (area builder ID 73885): in an interior cell
	// (or a ship) the whole cell, unless the workshop has linked collision primitives; outside, a radius
	// or the location's outpost border around it. A workshop placed at the player passes all three.

	// ---- Selecting objects in workshop mode -------------------------------------------------------

	// Each frame, workshop mode casts along the view (ID 121659) and asks, for each object hit in
	// turn, whether it can be picked: bool (void*, EngineData*, TESObjectREFR*, void*), ID 121612.
	// The first object it accepts becomes the pick (highlighted, editable with E). It accepts the
	// workshop's own items: the references in the engine's item table (below). The plugin replaces
	// the call, after checking that the five bytes there still call 121612.
	inline constexpr CallSite kPickFilter{ REL::ID(121659), 0x70E, "workshop pick filter" };
	inline constexpr REL::ID  PickFilter{ 121612 };
	// The pick pass's end: 121659 calls ID 121613 (update the pick) once per pass, with the first hit
	// the filter accepted, or with none.
	inline constexpr CallSite kPickUpdateHit{ REL::ID(121659), 0x78B, "workshop pick update (hit)" };
	inline constexpr CallSite kPickUpdateNone{ REL::ID(121659), 0x7FE, "workshop pick update (no hit)" };
	inline constexpr REL::ID  PickUpdate{ 121613 };

	// The engine's item table and the handle of the workshop it was built for (table + 0x98): the
	// workshop's linked-ref children under WorkshopItemKeyword. Rebuilt only when that handle differs.
	inline constexpr REL::ID ItemTable{ 928955 };
	inline constexpr REL::ID ItemTableWorkshopHandle{ 928965 };

	// void (ItemTable*, TESObjectREFR* workshop, std::uint32_t flag, void*). Fills the table; workshop
	// mode's start passes 1.
	inline constexpr REL::ID BuildItemTable{ 121522 };

	// void (TESObjectREFR* ref, TESObjectREFR* target, BGSKeyword*, bool). TESObjectREFR::SetLinkedRef:
	// also updates the target's linked-ref children (what BuildItemTable reads). Null target unlinks.
	inline constexpr REL::ID SetLinkedRef{ 64299 };

	// TESObjectREFR* (ExtraDataList*, BGSKeyword*, bool). The reference linked under a keyword; the
	// workshop code passes false.
	inline constexpr REL::ID GetLinkedRef{ 44922 };

	// Extra data 0x4D: the references linked to this one (its linked-ref children), as 121522 reads
	// it: count u32 at +0x18; the array is at +0x28 itself when the i32 at +0x20 is negative, else
	// +0x28 points to it. Entries are 16 bytes: the child's handle (u32) at +0, the keyword it links
	// with at +8.
	inline constexpr std::uint8_t kExtraLinkedChildren = 0x4D;

	// ExtraShipBlueprintSnapData (type 0xF7, set by its constructor at 0x140538d26): ship modules.
	inline constexpr std::uint8_t kExtraShipBlueprintSnapData = 0xF7;
	// SpaceshipFromShipModule (Starfield.esm KYWD): on most ship module forms (SMOD_*).
	inline constexpr std::uint32_t kShipModuleKeyword = 0x001BB401;

	// WorkshopStackedItemParentKEYWORD (Starfield.esm): an item standing on another links to it with
	// this; moving the one below moves it too.
	inline constexpr std::uint32_t kStackedItemParentKeyword = 0x001C5EDD;

	// void (TESObjectREFR*, const ObjectRefHandle& target, TESObjectCELL*, TESWorldSpace*,
	//       const NiPoint3& position, const NiPoint3& angle). The engine's MoveTo (as in DropOverhaul-SF;
	// the plugin moved its workshop with it in 0.1.0-0.2.0).
	inline constexpr REL::ID MoveTo{ 118176 };

	// TESObjectREFR virtual GetDisplayFullName (slot 0xF2, ID 63163 in its vtable): the name shown in
	// game, custom names (extra 0x96) first.
	inline constexpr std::size_t kDisplayNameSlot = 0xF2;

	// BSTEventSource<ShowHUDMessageEvent>* (). What Papyrus Debug.Notification (ID 117311) sends its
	// message through: { BSFixedString text; BSFixedString sound (empty); std::uint16_t 1 }. Same ID as
	// CommonLibSF's ShowHUDMessageEvent::GetEventSource, which has no event layout (as in DropOverhaul-SF).
	inline constexpr REL::ID HUDNotificationSource{ 86800 };

	// BSExtraData* (ExtraDataList*, std::uint8_t type). Same as in More Informative Console.
	inline constexpr REL::ID GetExtraData{ 37878 };

	// BGSKeyword* (global; the "WorkshopItem" default object's form: WorkshopItemKeyword, 00054BA6).
	// Workshop items are linked to their workshop under it.
	inline constexpr REL::ID WorkshopItemKeyword{ 913293 };
	inline constexpr std::uint32_t kWorkshopItemKeyword = 0x00054BA6;  // the same keyword, by form ID

	inline constexpr std::uint8_t kExtraAliasInstanceArray = 0x80;  // quest aliases

	// ExtraTeleport: a load door's link to its other side. The pick filter (in ID 73767) treats a door
	// as a load door when it has one whose data (Offset::TeleportData) isn't null.
	inline constexpr std::uint8_t kExtraTeleport = 0x29;
	// Workshop::ExtraData: the reference is a workshop.
	inline constexpr std::uint8_t kExtraWorkshop = 0xBC;

	// Extra data that marks a reference spawned as part of something larger (CommonLibSF's numbers,
	// which hold here for 0x29, 0x80, 0xBC and 0xF7). Every object whose edit crashed the game
	// (statics in a ship's habs, 0.11.4-0.14.0) carried all three; furniture that moved fine in the
	// same ship carried none.
	inline constexpr std::uint8_t kExtraSourcePackIn = 0xD4;           // ExtraSourcePackIn: spawned by a pack-in
	inline constexpr std::uint8_t kExtraGroupedPackin = 0xDA;          // ExtraGroupedPackin: a member of a pack-in group
	inline constexpr std::uint8_t kExtraBlueprintPartOrigin = 0xDD;   // ExtraBlueprintPartOriginData: spawned from a ship part's blueprint

	// bool (TESObjectREFR*, Members* out, bool): the pack-in group of a reference among the
	// workshop's items. Its group is the ExtraGroupedPackin ID (+0x58) of the reference or of its
	// parent under keyword 883421; the members are the workshop's items (WorkshopItemKeyword children)
	// with the same ID. The item table (ID 121523) makes one pack-in item of a group with more than
	// one member, and the pick, the highlight, the menu's actions, moving and removing all go by it
	// (16 callers). Pieces of one hab (its walls, sink, toilet...) share one ID, so two of them made
	// the workshop's items became one pack-in item. Its first bytes: mov [rsp+8], rbx.
	inline constexpr REL::ID PackInGroup{ 73727 };

	// Editing an object (the edit's start, ID 121556): the form to edit comes from ID 73774
	// `EditForm* (EditForm* out, WorkshopItem* item)`, which takes the item's reference (by its handle)
	// and gives the pack-in it came from (ExtraGroupedPackin +0x40) when the reference has one, else
	// its base. ID 121602 then treats a pack-in form as a pack-in item (ID 121601 calls the current
	// item's slot 0x200, which only the pack-in item classes have): a reference with pack-in data held
	// as a single object (one the plugin made the workshop's) crashed the game there.
	inline constexpr REL::ID   EditForm{ 73774 };
	inline constexpr CallSite  kEditForm{ REL::ID(121556), 0x73, "workshop edit start's form lookup" };
	// Workshop item classes' vtables: SingleWorkshopItem (64 slots), PackinWorkshopItem and its
	// subclass DecoratedHabWorkshopItem (65).
	inline constexpr REL::ID SingleWorkshopItemVtable{ 430818 };
	inline constexpr REL::ID PackinWorkshopItemVtable{ 430826 };
	inline constexpr REL::ID DecoratedHabWorkshopItemVtable{ 430834 };

	// bool (TESObjectREFR*). "A door that opens in place" (no linked teleport, or a keyword): the
	// pick filter accepts these so you can open them, and the workshop menu then offers "open",
	// which takes E from "move".
	inline constexpr REL::ID OpenableDoor{ 73767 };

	// std::uint8_t (TESObjectREFR*): an object's open state, from its base form's kind (doors,
	// activators, containers...): 0 none, 1 open, 2 opening, 3 closed, 4 closing. Papyrus
	// GetOpenState (ID 118317) returns it.
	inline constexpr REL::ID GetOpenState{ 47134 };
	// void (VM*, std::uint32_t stackID, TESObjectREFR*, bool open): Papyrus ObjectReference.SetOpen.
	// Only the reference and the bool are read: when the open state says closed or closing (open) or
	// open or opening (close), it opens or closes linked doors (63380) and sends the animation event
	// "Open" or "Close" (63455). No lock, activation block or script is consulted.
	inline constexpr REL::ID SetOpen{ 118464 };

	// bool (TESObjectREFR*). Whether workshop mode treats the reference as the workshop's item, which
	// is what gives the menu its "move" action: in the item table (InItemTable), and then (with the
	// default [Workshop] settings bCycleSnapBehaviorOnEdit and bWorkshopSnapBehaviorSupportsUnsnapped)
	// either snapped to a parent that is an item too, or unsnapped with a snap behaviour
	// (SnapBehaviorQuery + SnapBehavior), which needs a snap template (SnapTemplate).
	inline constexpr REL::ID IsWorkshopItem{ 121749 };

	// Diagnostics for IsWorkshopItem's parts:
	// bool (TESObjectREFR*): in the item table, entry byte +0x40 = 1.
	inline constexpr REL::ID InItemTable{ 121751 };
	// SnapState* (SnapState* out, TESObjectREFR*): what the reference is snapped to; state 2 = snapped.
	inline constexpr REL::ID SnapState{ 121746 };
	// SnapQuery* (SnapQuery* out, TESObjectREFR*, TESObjectREFR* parent) and void* (SnapQuery*): the
	// snap behaviour for the reference, or null.
	inline constexpr REL::ID SnapBehaviorQuery{ 121747 };
	inline constexpr REL::ID SnapBehavior{ 121745 };
	// void* (TESObjectREFR*): the reference's snap template (from its base object), or null.
	inline constexpr REL::ID SnapTemplate{ 60020 };

	// The workshop menu's calls to OpenableDoor for the object you aim at: the list of its actions
	// (adds "open", action 0x1000) and its label.
	inline constexpr CallSite kMenuActions{ REL::ID(90236), 0x2CA, "workshop menu actions" };
	inline constexpr CallSite kMenuLabel{ REL::ID(90242), 0x705, "workshop menu label" };

	// std::uint32_t (const std::uint32_t* handleA, const std::uint32_t* handleB). The actions the
	// workshop menu offers for the object you aim at (handleB), as flags; E sends the first that
	// applies, "open" (0x1000) before "move" (1). Called from ID 90241 and ID 95866.
	inline constexpr REL::ID   MenuActionFlags{ 90236 };
	inline constexpr CallSite  kMenuFlagsA{ REL::ID(90241), 0x1E, "workshop menu action list" };
	inline constexpr CallSite  kMenuFlagsB{ REL::ID(95866), 0x2C, "workshop menu action list (2)" };
	namespace Offset
	{
		inline constexpr std::ptrdiff_t SaveQueuedTasks = 0x50;
		inline constexpr std::ptrdiff_t SaveRequestKind = 0x54;
	}
	inline constexpr std::uint32_t kSaveTaskAutosave = 0x1;

	// The workshop engine runs each event as a BSService command (TCmd<lambda, Event>), queued with
	// its run function at cmd+8 (the same function as vtable slot 1, but the queue calls cmd+8, so
	// patching the slot changes nothing): service = cmd+0x10, and if allowed, the service's state
	// (+0x490) handles the event (edit: state slot 0xC8; commit 0xB8; cancel 0xB0). Not hooked.
	inline constexpr REL::ID EditItemCommandVtable{ 466522 };
	inline constexpr REL::ID CommitCommandVtable{ 466568 };
	inline constexpr REL::ID CancelCommandVtable{ 466554 };
	// E on one of the workshop's own items (121800): CycleBehaviorEvent or RevertBehaviorEvent (by a
	// setting byte), which start its edit; on anything else, EditItemEvent with the object at
	// cmd+0x20 (the event at +0x18: its vtable, then the reference).
	inline constexpr REL::ID CycleCommandVtable{ 466560 };
	inline constexpr REL::ID RevertCommandVtable{ 466558 };
	// The workshop engine service (BSService) the menu posts its event commands to (cmd+0x10); its
	// state at +0x490.
	inline constexpr REL::ID WorkshopService{ 928905 };
	// The engine's states are static objects; the service's state (+0x490) points at one, whose first
	// field is its vtable. StateIdle (vtable 466669) is the state outside workshop mode; in workshop
	// mode the engine rests in StateInspect (vtable 467015, object ID 839264, entered by ID 121412),
	// which handles the item events (RemoveItemEvent: slot 0xC0; NewItemEvent: 0xF0; EditItemEvent:
	// 0xC8); StateIdle's slots for those do nothing. Neither derives from WorkshopModeState, the base
	// of the busy states (placement, snapping, waiting for 3D, ...).
	inline constexpr REL::ID StateIdleVtable{ 466669 };
	inline constexpr REL::ID StateInspectVtable{ 467015 };

	// The workshop's item events (BSTEventSource getters; the vtables check what they return). Sent
	// synchronously (BSTEventSource::Notify) by the workshop item classes when an item is built
	// (Workshop::ItemPlacedEvent: SingleWorkshopItem's slot 0xA0, ID 74096; pack-ins: 74153), moved
	// (ItemMovedEvent: slot 0x90 through ID 74087) and removed (ItemRemovedEvent: the engine's remove,
	// ID 121619). Placed: {u8, workshop +0x8, item +0x10, player +0x18}; moved and removed: {workshop,
	// item +0x8, player +0x10}, all NiPointer<TESObjectREFR>.
	inline constexpr REL::ID ItemPlacedSource{ 73963 };
	inline constexpr REL::ID ItemPlacedSourceVtable{ 430723 };
	inline constexpr REL::ID ItemRemovedSource{ 73964 };
	inline constexpr REL::ID ItemRemovedSourceVtable{ 430725 };
	inline constexpr REL::ID ItemMovedSource{ 73952 };
	inline constexpr REL::ID ItemMovedSourceVtable{ 430781 };

	// void (u32 handle). The workshop menu's Delete (action 0x10 in ID 96259): removes an item the way
	// the game does, refunding what it cost. It asks first (Yes / No message box) where the game asks,
	// otherwise posts RemoveItemEvent {vtable 467301, the reference} to the engine, whose StateInspect
	// removes it (and what belongs with it) through ID 121619.
	inline constexpr REL::ID RemoveItem{ 121801 };
	namespace Offset
	{
		inline constexpr std::ptrdiff_t CommandService = 0x10;
		inline constexpr std::ptrdiff_t EditItemCommandRef = 0x20;
		inline constexpr std::ptrdiff_t ServiceState = 0x490;
	}
	inline constexpr std::uint32_t kSaveRequestAutosave = 3;

	inline constexpr std::uint32_t kActionMove = 0x1;
	inline constexpr std::uint32_t kActionMoveItem = 0x100;     // for the workshop's own items
	inline constexpr std::uint32_t kActionMoveItemAlt = 0x400;  // the same, another variant

	// void (const MenuActionEvent*). The workshop menu's action handler: reads the action at
	// Offset::MenuAction. 1, 0x100 and 0x400 ("move", E) end in a jump to ID 121800, which posts EditItemEvent; 0x1000
	// ("open") posts ActivateItemEvent for the aimed-at object.
	inline constexpr REL::ID MenuActionHandler{ 96259 };
	// The two ways actions reach the handler: a call from ID 96258, and the jump in the menu's event
	// sink thunk (ID 96291: add rcx, 0x10; jmp).
	inline constexpr CallSite kActionCall{ REL::ID(96258), 0xC9, "workshop menu action call" };
	inline constexpr CallSite kActionSinkJump{ REL::ID(96291), 0x4, "workshop menu action event" };
	inline constexpr std::uint32_t kActionOpen = 0x1000;
	// "Delete" (R): deletes the menu's selected object, a handle the menu keeps at
	// [*event] + Offset::MenuSelectedHandle (not necessarily the object you aim at, PickHandle). The
	// menu takes it (IDs 96261, 96290) from the engine's current item (CurrentItem's handle), with the
	// pick handle beside it at +0x634, and clears both after the delete.
	inline constexpr std::uint32_t kActionDelete = 0x10;

	// The main loop's menu update (ID 99438) calls the function that advances the open menus' movies
	// (ID 130455: void (UI*, void*, void*)) twice; after it, the plugin adjusts the workshop menu.
	inline constexpr REL::ID   AdvanceMenus{ 130455 };
	inline constexpr CallSite  kAdvanceMenusA{ REL::ID(99438), 0x228, "menu update A" };
	inline constexpr CallSite  kAdvanceMenusB{ REL::ID(99438), 0x2A1, "menu update B" };

	// std::uint32_t (global): the handle of the object you aim at in workshop mode.
	inline constexpr REL::ID PickHandle{ 928943 };

	// The engine's current item (engine data +0x268, a shared pointer to a Workshop item object): set by
	// the pick (ID 121611) from the item-table entry of the object you aim at (ID 121385), and left as
	// it was when that object has none. The item's vfunc 8 (+0x40) writes its reference's handle: a
	// single item's own reference (+0x50, ID 74092), but for a pack-in (PackinWorkshopItem,
	// DecoratedHabWorkshopItem: +0xE0, ID 74162) the pack-in's reference, not the piece you aim at.
	inline constexpr REL::ID CurrentItem{ 928929 };

	// The workshop engine's data (the third argument of its state handlers); the workshop in use is at
	// Offset::EngineWorkshop, null outside workshop mode.
	inline constexpr REL::ID EngineData{ 928921 };

	// void (TESObjectREFR*, bool): sets or clears the reference's disabled flag (in-game flags +0x2C
	// bit 0) and records the change for the save. Part of Papyrus Delete (118266), before SetDelete.
	inline constexpr REL::ID SetDisabledFlag{ 63305 };

	// BGSSaveLoadManager* (CommonLibSF's singleton ID). The game requests an autosave by setting bit
	// 0x1 of its queued tasks (+0x50), after setting +0x54 to 3, each only if SaveAllowed(manager,
	// false) says so (IDs 65988, 88689, 93638, 95846 do exactly this).
	inline constexpr REL::ID SaveLoadManager{ 883588 };
	// bool (BGSSaveLoadManager*, bool). CommonLibSF calls it IsLoadingAllowed.
	inline constexpr REL::ID SaveAllowed{ 98657 };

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
		inline constexpr std::size_t FormFlags = 0x20;     // std::uint32_t; bit 5 = deleted (the pick filter's check)
		inline constexpr std::size_t InGameFlags = 0x2C;   // std::uint16_t; bit 0 = disabled
		inline constexpr std::size_t FormID = 0x28;    // std::uint32_t
		inline constexpr std::size_t FormType = 0x2E;  // std::uint8_t; 0x1E = activator

		// TESObjectREFR (game code: the workshop area builder and MoveTo's callers)
		inline constexpr std::size_t RefAngle = 0x80;       // NiPoint3, radians
		inline constexpr std::size_t RefPosition = 0x8C;    // NiPoint3
		inline constexpr std::size_t RefBaseObject = 0x98;  // TESBoundObject*
		inline constexpr std::size_t RefParentCell = 0xB0;  // TESObjectCELL*
		inline constexpr std::size_t RefExtraData = 0xC8;   // ExtraDataList*

		// The workshop menu's action event
		inline constexpr std::size_t MenuAction = 0x8;  // std::uint32_t
		inline constexpr std::size_t MenuSelectedHandle = 0x630;  // in the object the event points to first

		// ExtraTeleport
		inline constexpr std::size_t TeleportData = 0x18;  // door teleport data*, null when unlinked

		// Workshop engine data (passed to the pick filter): the workshop in use.
		inline constexpr std::size_t EngineWorkshop = 0x608;  // TESObjectREFR*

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

	namespace FormType
	{
		inline constexpr std::uint8_t Activator = 0x1E;
		inline constexpr std::uint8_t TalkingActivator = 0x1F;
		inline constexpr std::uint8_t Armor = 0x22;
		inline constexpr std::uint8_t Book = 0x23;
		inline constexpr std::uint8_t Container = 0x24;
		inline constexpr std::uint8_t Door = 0x25;
		inline constexpr std::uint8_t Ingredient = 0x26;
		inline constexpr std::uint8_t Light = 0x27;
		inline constexpr std::uint8_t Misc = 0x28;
		inline constexpr std::uint8_t Static = 0x29;
		inline constexpr std::uint8_t StaticCollection = 0x2A;
		inline constexpr std::uint8_t PackIn = 0x2B;
		inline constexpr std::uint8_t MovableStatic = 0x2C;
		inline constexpr std::uint8_t Flora = 0x2E;
		inline constexpr std::uint8_t Furniture = 0x2F;
		inline constexpr std::uint8_t Weapon = 0x30;
		inline constexpr std::uint8_t Ammo = 0x31;
		inline constexpr std::uint8_t Key = 0x35;
		inline constexpr std::uint8_t Ingestible = 0x36;
		inline constexpr std::uint8_t Note = 0x39;
		inline constexpr std::uint8_t Terminal = 0x3E;
		inline constexpr std::uint8_t GenericBaseForm = 0x41;
		inline constexpr std::uint8_t Reference = 0x4A;  // TESObjectREFR (0x4B: actors)
	}
	inline constexpr std::uint8_t kFormTypeActivator = FormType::Activator;
}
