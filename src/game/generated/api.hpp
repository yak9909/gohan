// 生成物。編集しない（export_game_api.py が作り直す）。
// build: acnl_jpn_v15
// code SHA256: c635af8f08937b66f123b91b02391a68c034393320cdb94d603b9291383faabb
#pragma once
#include <cstdint>

namespace gohan::game::generated {

struct AcnlMenuScreenNodeF006;
struct AcnlMenuScreenListF006;
struct AcnlIntrusiveNodeF010;
struct AcnlUiAnimStorageF010;
struct AcnlDragIconGroupF010;
struct AcnlPartsDragNodeF010;
struct AcnlDragControlPrefixF010;
struct DragIconControl;
struct NwLytAnimTransform;
struct UiAnim;
struct ItemDragWindow;
struct AcnlBsMenuChestPrefixF006;
struct AcnlButtonNodeSetupF011;
struct AcnlChangeStockItemPrefixF006;
struct AcnlDragEndpointsF008;
struct AcnlDragIconGroupF012;
struct AcnlEncryptedValueF010;
struct AcnlFurnitureFootprint_F016;
struct ItemID;
struct ItemParamRecord;
struct AcnlFurnitureLifecyclePrefix_F016;
struct AcnlFurniturePlacementRecord_F016;
struct PlayerLookRecord;
struct AcnlPlayerSave;
struct AcnlGardenSavePrefix;
struct AcnlItemDragIconNodeF009;
struct AcnlItemOptionDescriptorF010;
struct AcnlItemSelectRowF010;
struct AcnlItemSelectSystemPrefixF010;
struct AcnlPadReaderPrefix;
struct AcnlPadState;
struct AcnlPartsDragNodeF012;
struct AcnlPlayerInventoryFinanceF010;
struct RoomCameraPmf8;
struct AcnlRoomCameraPrefix;
struct AcnlTouchState;
struct AcnlUiMtx34F005;
struct AcnlUiPoint2;
struct AcnlUiPoint2I;
struct AcnlUiPoint3F005;
struct AcnlUiRectF005;
struct ArcResAccReader;
struct BankTable;
struct BankHandle;
struct ItemSelectNameWindow;
struct NwLytDrawInfoVtable;
struct NwFontCharWidths;
struct NwFontCmap;
struct NwFontCwdh;
struct NwFontTglp;
struct NwFontFinf;
struct NwFontGlyph;
struct NwFontResFontVtable;
struct NwFontResFont;
struct NwFontGlyphTextureDescriptor;
struct NwFontTextBatchGlyph;
struct NwFontTextBatchPrefix;
struct NwLytTextWork;
struct NwLytDrawInfo;
struct NwLytPaneLink;
struct NwLytAnimationLinkList;
struct NwLytAnimationLink;
struct NwLytDrawContext;
struct NwLytPaneVtable;
struct NwLytPane;
struct SsysMaLayoutNodeVtable;
struct SsysMaLayoutNode;
struct LetterDragItemWindow;
struct ButtonActionControl;
struct ItemSelectWindow;
struct script_ChoiceStandardItem;
struct BsMenuItem;
struct ButtonActionNode;
struct BsMenuMapList;
struct BsMenuRoomLightSwitch_T022;
struct BsShadowMapCommandEntry;
struct CameraViewPrefix;
struct CellPhoneKeyCycle;
struct CommonScrollBar;
struct DragIconGroupSetupParams;
struct DropData;
struct FgobjDrawFuncPmf;
struct FgobjObject;
struct GfxCamera;
struct GfxRenderContext;
struct GohanNativeDate;
struct InstSelect8;
struct NwFontCmapScanPair;
struct NwFontCmapScanPrefix;
struct NwFontTagProcessorVtable;
struct NwFontTagProcessor;
struct NwFontTextWriter;
struct NwLytAlphaCompare;
struct NwLytBlendMode;
struct NwLytDrawer;
struct NwLytMaterialVtable;
struct NwLytTexMap;
struct NwLytMaterial;
struct NwLytTexCoordQuad;
struct NwLytPicture;
struct NwLytPictureVtable;
struct NwLytTevStage;
struct NwLytTexCoordGen;
struct NwLytTexSrt;
struct NwLytTextBox;
struct NwLytTextBoxVtable;
struct PlayerFaceSlot;
struct PlayerHeadSlot;
struct PlayerModel;
struct PlayerPartBanks;
struct RoomCameraInterpolation16;
struct RoomCameraProfile20;
struct ScriptWordFix38;
struct SeadControllerBasePrefix;
struct SeadOffsetList;
struct SeadControllerPrefix;
struct SeadControllerMgrPrefix;
struct SeadControllerWrapperPrefix;
struct SeadCtrControllerVtable;
struct SeadExpHeapBlock;
struct SeadExpHeapList;
struct SeadExpHeapVtable;
struct SeadExpHeapPrefix;
struct SoundMgr;
struct SsysMaAllocatorVtable;
struct SsysMaAllocator;
struct SsysMaLayoutList;
struct SsysMaLayoutMgr;
struct T022_GraphicMemoryMgrPrefix;
struct T022_ModelHolderPrefix;
struct T022_RoomWallPartPrefix;
struct T022_RoomViewSurfacePrefix;
struct TextManager;

enum ACNL_TransferType : std::uint32_t
{
  ACNL_TRANSFER_TOWN = 0xC,
};
static_assert(sizeof(ACNL_TransferType) == 4);

#pragma pack(push, 2)
struct AcnlMenuScreenNodeF006
{
  void *vptr;
  AcnlMenuScreenNodeF006 *prev;
  AcnlMenuScreenNodeF006 *next;
  void *actor;
  std::uint8_t menu_id;
  std::uint8_t padding[3];
};
#pragma pack(pop)

#pragma pack(push, 2)
struct AcnlMenuScreenListF006
{
  void *vptr;
  AcnlMenuScreenNodeF006 *head;
  AcnlMenuScreenNodeF006 *tail;
};
#pragma pack(pop)

#pragma pack(push, 2)
struct AcnlIntrusiveNodeF010
{
  void **vtable;
  struct AcnlIntrusiveNodeF010 *prev;
  struct AcnlIntrusiveNodeF010 *next;
};
#pragma pack(pop)

#pragma pack(push, 2)
struct AcnlUiAnimStorageF010
{
  std::uint8_t storage[40];
};
#pragma pack(pop)

#pragma pack(push, 2)
struct AcnlDragIconGroupF010
{
  AcnlMenuScreenListF006 nodes;
  AcnlIntrusiveNodeF010 registry;
  void *layout;
  void *source_pane;
  AcnlUiAnimStorageF010 select_anim;
  unsigned int unknown72;
  AcnlUiAnimStorageF010 animations[6];
  std::uint8_t flags316[4];
};
#pragma pack(pop)

#pragma pack(push, 2)
struct AcnlPartsDragNodeF010
{
  std::uint8_t button[224];
  AcnlUiAnimStorageF010 drag_anim;
  unsigned int mode;
  std::uint8_t unknown268[24];
  AcnlDragIconGroupF010 *group;
  std::uint16_t unknown296;
  std::uint16_t unknown298;
  std::uint8_t active;
  std::uint8_t enabled;
  std::uint8_t pad[2];
};
#pragma pack(pop)

#pragma pack(push, 2)
struct AcnlDragControlPrefixF010
{
  AcnlMenuScreenListF006 nodes;
  std::uint8_t unknown12[168];
  AcnlPartsDragNodeF010 *source;
  unsigned int state_calc;
  unsigned int state_adjust;
  std::uint8_t unknown192[16];
  std::uint16_t input_mode;
  std::uint8_t source_order;
  std::uint8_t pad211;
  unsigned int flags;
  int repeat_counter;
  int repeat_threshold;
  std::uint8_t first_repeat;
  std::uint8_t pad225[3];
  AcnlMenuScreenListF006 groups;
  std::uint8_t unknown240[8];
  std::uint8_t dragging;
  std::uint8_t unknown249[11];
  AcnlPartsDragNodeF010 *target;
};
#pragma pack(pop)

#pragma pack(push, 2)

struct DragIconControl
{
  AcnlDragControlPrefixF010 base;
  std::uint8_t unknown_264[16];
};
#pragma pack(pop)

struct NwLytAnimTransform;

#pragma pack(push, 4)

struct UiAnim
{
  void *vptr;
  float total_frames;
  float cur_time;
  float prev_time;
  float rate;
  std::uint8_t flags;
  std::uint8_t unk_15[3];
  NwLytAnimTransform *transform;
  std::uint8_t bound;
  std::uint8_t unk_1D[1];
  std::uint16_t content_count;
  void *content_work;
  std::uint8_t unk_24[4];
};
#pragma pack(pop)

#pragma pack(push, 2)

struct ItemDragWindow
{
  void *vtable;
  const char *state_name;
  std::uint8_t state_active;
  std::uint8_t unknown_9[3];
  void *state_calc;
  int state_adjust;
  unsigned int state_frames;
  std::uint8_t state_changed;
  std::uint8_t unknown_25[3];
  void *state_table;
  unsigned int state_count;
  std::uint8_t layout[332];
  std::uint8_t layout_2[332];
  std::uint8_t arc_readers[1168];
  UiAnim anims_a[3];
  UiAnim *active_anim;
  UiAnim anims_b[5];
  std::uint8_t item_nodes[14016];
  std::uint8_t parts_nodes[1216];
  std::uint8_t variant_nodes[14656];
  std::uint8_t unknown_32080[1440];
  DragIconControl drag_control;
  std::uint8_t unknown_33800[41];
  std::uint8_t use_variant_nodes;
  std::uint8_t unknown_33842[54];
};
#pragma pack(pop)

#pragma pack(push, 2)
struct AcnlBsMenuChestPrefixF006
{
  void *vtable;
  std::uint8_t unknown_4[4];
  unsigned int menu_id;
  std::uint8_t unknown_12[28];
  void *state_vtable;
  const char *state_name;
  std::uint8_t state_active;
  std::uint8_t unknown_49[3];
  void *state_calc;
  int state_adjust;
  unsigned int state_frames;
  std::uint8_t state_changed;
  std::uint8_t unknown_65[3];
  void *state_table;
  unsigned int state_count;
  void *cabinet;
  ItemDragWindow item_drag_window;
  DragIconControl drag_control;
  std::uint8_t choice_window[3172];
  std::uint8_t item_name_window[1264];
  int hovered_index;
  int named_index;
  std::uint8_t input_locked;
  std::uint8_t unknown_38701[3];
  unsigned int build_step;
};
#pragma pack(pop)

#pragma pack(push, 2)
struct AcnlButtonNodeSetupF011
{
  void *hit_pane;
  void *animation_group;
  unsigned int unknown8;
  unsigned int unknown12;
  unsigned int shortcut;
  unsigned int index;
  unsigned int flags;
};
#pragma pack(pop)

enum AcnlCatalogSoundId_F015 : std::uint32_t
{
  ACNL_SE_SYS_BOOK_ICON_SELECTED_F015 = 0x1000413,
  ACNL_SE_SYS_CTLG_TOP_BTN_SELECTED_F015 = 0x100046C,
};
static_assert(sizeof(AcnlCatalogSoundId_F015) == 4);

#pragma pack(push, 2)
struct AcnlChangeStockItemPrefixF006
{
  void *vtable;
  const char *base_state_name;
  std::uint8_t base_state_active;
  std::uint8_t unknown_9[3];
  void *base_state_calc;
  int base_state_adjust;
  unsigned int base_state_frames;
  std::uint8_t base_state_changed;
  std::uint8_t unknown_25[3];
  void *base_state_table;
  unsigned int base_state_count;
  const char *base_layout_name;
  std::uint8_t arc_reader[584];
  std::uint8_t base_layout[332];
  std::uint8_t in_anim[40];
  std::uint8_t out_anim[40];
  std::uint8_t base_controls[1584];
  unsigned int base_build_step;
  void *state_vtable;
  const char *state_name;
  std::uint8_t state_active;
  std::uint8_t unknown_2633[3];
  void *state_calc;
  int state_adjust;
  unsigned int state_frames;
  std::uint8_t state_changed;
  std::uint8_t unknown_2649[3];
  void *state_table;
  unsigned int state_count;
  const char *slot_layout_name;
  const char **tab_groups;
  const char *slot_position_name;
  std::uint8_t slot_layout[332];
  std::uint8_t animations[360];
  void *active_scroll_anim;
  std::uint8_t unknown_3368[8];
  void *slot_root_pane;
  std::uint8_t tab_and_page_nodes[1824];
  std::uint8_t tab_controls[320];
  std::uint8_t page_controls[320];
  std::uint8_t total_page_text[196];
  std::uint8_t current_page_text[196];
  unsigned int current_tab;
  unsigned int page_by_tab[4];
  unsigned int page_count;
  unsigned int controls_index_base;
  unsigned int page_sound;
  unsigned int chosen_control;
  std::uint8_t tabs_enabled;
  std::uint8_t unknown_6273[3];
  unsigned int build_step;
  std::uint8_t item_widgets[8760];
  std::uint8_t item_cursor[480];
  std::uint8_t setup_done;
  std::uint8_t unknown_15521[3];
  unsigned int item_index_base;
};
#pragma pack(pop)

#pragma pack(push, 2)
struct AcnlDragEndpointsF008
{
  std::uint8_t unknown_0[180];
  void *source_node;
  std::uint8_t unknown_184[76];
  void *target_node;
};
#pragma pack(pop)

#pragma pack(push, 2)
struct AcnlDragIconGroupF012
{
  AcnlMenuScreenListF006 nodes;
  unsigned int registry[3];
  void *layout;
  void *pane;
  AcnlUiAnimStorageF010 select_anim;
  unsigned int unknown72;
  AcnlUiAnimStorageF010 animations[6];
  std::uint8_t active;
  std::uint8_t can_start_drag;
  std::uint8_t can_click;
  std::uint8_t can_receive_drop;
};
#pragma pack(pop)

#pragma pack(push, 2)

struct AcnlEncryptedValueF010
{
  unsigned int ciphertext;              
  std::uint16_t salt;                
  std::uint8_t rotation;             
  std::uint8_t checksum;             
};
#pragma pack(pop)

#pragma pack(push, 2)
struct AcnlFurnitureFootprint_F016
{
  std::uint8_t kind;
  std::uint8_t rotation;
};
#pragma pack(pop)

#pragma pack(push, 2)
struct ItemID
{
  std::uint16_t id;
  std::uint16_t flags;
};
#pragma pack(pop)

#pragma pack(push, 2)
struct ItemParamRecord
{
  std::uint8_t unknown_00[10];
  std::uint8_t category;
  std::uint8_t unknown_0B[6];
  std::uint8_t furnitureFamily;
  std::uint8_t unknown_12[7];
  std::uint8_t placementInfo;
  std::uint8_t unknown_1A[4];
};
#pragma pack(pop)

#pragma pack(push, 2)
struct AcnlFurnitureLifecyclePrefix_F016
{
  void *vtable;
  std::uint8_t unknown04[11];
  std::uint8_t destroyRequested;
  std::uint8_t unknown10[86];
  std::uint8_t createFlags;
  std::uint8_t unknown67[1405];
  ItemID item;
  std::uint8_t spawnX;
  std::uint8_t spawnZ;
  std::uint8_t spawnRotation;
  std::uint8_t spawnLayer;
  std::uint8_t requestKind;
  std::uint8_t gap5ED[3];
  const ItemParamRecord *itemParam;
  void *furnitureInfo;
  std::uint8_t state;
  std::uint8_t gap5F9[363];
  std::uint16_t behavior_flags;
  std::uint8_t gap766[78];
  std::uint8_t currentLayer;
};
#pragma pack(pop)

#pragma pack(push, 2)
struct AcnlFurniturePlacementRecord_F016
{
  ItemID item;
  std::uint8_t x;
  std::uint8_t z;
  std::uint8_t rotation;
  std::uint8_t layer;
  std::uint8_t requestKind;
  std::uint8_t reserved[3];
};
#pragma pack(pop)

enum AcnlFurnitureState_F016 : std::uint32_t
{
  FtrStateReady_F016 = 0x2,
  FtrStateDestroyImmediately_F016 = 0x7,
};
static_assert(sizeof(AcnlFurnitureState_F016) == 4);

#pragma pack(push, 1)
struct PlayerLookRecord
{
  std::uint8_t hair_style;
  std::uint8_t hair_color;
  std::uint8_t face;
  std::uint8_t eye_color;
  std::uint8_t tan;
  std::uint8_t unk_5;
  struct ItemID outfit[8];
  std::uint8_t unk_26;
};
#pragma pack(pop)

#pragma pack(push, 4)

struct AcnlPlayerSave
{
  std::uint8_t unk_0[4];
  struct PlayerLookRecord look;
  std::uint8_t unk_2B[21613];
  std::uint8_t mii[168];
  std::uint8_t unk_5540[122];
  std::uint8_t gender_flags;
  std::uint8_t unk_55BB[339];
  std::uint8_t mii_mask_flags;
  std::uint8_t unk_570F[5245];
  AcnlEncryptedValueF010 bank;          
  std::uint8_t unk_6B94[8];
  AcnlEncryptedValueF010 medals;        
  std::uint8_t unk_6BA4[868];
  AcnlEncryptedValueF010 wallet;        
  std::uint8_t unk_6F10[7692];
  AcnlEncryptedValueF010 meow_coupons;  
  std::uint8_t unk_8D24[5980];
};
#pragma pack(pop)

#pragma pack(push, 4)

struct AcnlGardenSavePrefix
{
  std::uint8_t unk_0[160];
  AcnlPlayerSave players[4];            
  std::uint8_t unk_292A0[269120];
  AcnlEncryptedValueF010 turnip_prices[12]; 
};
#pragma pack(pop)

#pragma pack(push, 2)
struct AcnlItemDragIconNodeF009
{
  unsigned int vtable;
  std::uint8_t unknown004[213];
  std::uint8_t icon_interaction;
  std::uint8_t unknown218[83];
  std::uint8_t accepts_input;
  std::uint8_t unknown302[2];
  void *icon_accessor;
  std::uint8_t layout_storage[332];
  void *disabled_animation;
  std::uint8_t unknown644[20];
  void *number_pane;
  void *selection_pane;
  std::uint16_t item_id;
  std::uint16_t item_flags;
  std::uint8_t unknown676[200];
};
#pragma pack(pop)

#pragma pack(push, 2)
struct AcnlItemOptionDescriptorF010
{
  std::uint8_t text_kind;
  std::uint8_t pad1[3];
  unsigned int clear_text;
  const char *message_archive;
  int message_index;
  unsigned int flags0;
  unsigned int flags1;
  unsigned int action_id;
  std::uint8_t sound_kind;
  std::uint8_t text_flags[3];
};
#pragma pack(pop)

#pragma pack(push, 2)
struct AcnlItemSelectRowF010
{
  unsigned int flags0;
  unsigned int flags1;
  std::uint8_t word[156];
  std::uint8_t sound_kind;
  std::uint8_t pad[3];
  unsigned int action_id;
};
#pragma pack(pop)

#pragma pack(push, 2)
struct AcnlItemSelectSystemPrefixF010
{
  void **vtable;
  std::uint8_t preparing;
  std::uint8_t pad[3];
  unsigned int count;
  AcnlItemSelectRowF010 *rows;
  unsigned int capacity;
  AcnlItemSelectRowF010 name;
  int cancel_index;
  std::uint8_t flags196[6];
  std::uint8_t unknown202[14];
  std::uint8_t built;
  std::uint8_t pad217[3];
};
#pragma pack(pop)

enum AcnlKeyboardResultF007 : std::uint32_t
{
  AcnlKeyboard_KeepPrevious = 0xFFFFFFFF,
  AcnlKeyboard_Cancel = 0x1,
  AcnlKeyboard_Submit = 0x2,
};
static_assert(sizeof(AcnlKeyboardResultF007) == 4);

#pragma pack(push, 2)

struct AcnlPadReaderPrefix
{
  void *handle;
  unsigned int unk_4;
  unsigned int previous_held;
  std::uint8_t unk_C[36];
  bool resync_previous_held_pending;    
};
#pragma pack(pop)

#pragma pack(push, 2)

struct AcnlPadState
{
  unsigned int held;
  unsigned int pressed;
  unsigned int released;
  std::int16_t circle_x;
  std::int16_t circle_y;
};
#pragma pack(pop)

#pragma pack(push, 2)
struct AcnlPartsDragNodeF012
{
  std::uint8_t button[224];
  AcnlUiAnimStorageF010 drag_anim;
  void *drop_hit_pane;
  std::uint8_t unknown268[24];
  AcnlDragIconGroupF012 *group;
  std::uint16_t touch_x;
  std::uint16_t touch_y;
  std::uint8_t active;
  std::uint8_t enabled;
  std::uint8_t pad[2];
};
#pragma pack(pop)

#pragma pack(push, 2)
struct AcnlPlayerInventoryFinanceF010
{
  std::uint8_t unknown0[27532];
  AcnlEncryptedValueF010 bank;
  AcnlEncryptedValueF010 loan;
  AcnlEncryptedValueF010 medals;
  std::uint8_t unknown_after_medals[44];
  ItemID pocket[16];
  std::uint8_t pocket_flags[16];
  std::uint8_t unknown_after_pocket[744];
  AcnlEncryptedValueF010 wallet;
  std::uint8_t unknown_after_wallet[9184];
  ItemID storage[180];
};
#pragma pack(pop)

enum AcnlPointerFlags : std::uint32_t
{
  AcnlPointerFlags_Valid = 0x1,
  AcnlPointerFlags_Pressed = 0x2,
  AcnlPointerFlags_Released = 0x4,
  AcnlPointerFlags_ClearPosition = 0x8,
};
static_assert(sizeof(AcnlPointerFlags) == 4);

#pragma pack(push, 2)
struct RoomCameraPmf8
{
  unsigned int functionOrOffset;
  signed int thisAdjustmentTag;
};
#pragma pack(pop)

#pragma pack(push, 2)
struct AcnlRoomCameraPrefix
{
  void *vtable;
  float base[3];
  float offset[3];
  std::uint16_t polar;
  std::uint16_t yaw;
  float distance;
  float target[3];
  float eye[3];
  std::uint8_t gap_3C[182];
  std::uint8_t mode;
  std::uint8_t requestedMode;
  std::uint8_t gap_F4[32];
  float targetBase[3];
  float targetOffset[3];
  std::uint16_t targetPolar;
  std::uint16_t targetYaw;
  float targetDistance;
  std::uint8_t gap_134[1];
  std::int8_t interpolationId;
  std::uint8_t gap_136[6];
  const std::uint8_t *profileIds;
  RoomCameraPmf8 yawSetter;
  RoomCameraPmf8 verticalSetter;
  std::uint8_t gap_150[4];
  float transitionFrame;
  std::uint8_t gap_158[80];
  std::uint8_t yawIndex;
  std::uint8_t verticalIndex;
  std::uint8_t gap_1AA[16];
  std::uint8_t inputBlocked;
};
#pragma pack(pop)

#pragma pack(push, 1)

struct AcnlTouchState
{
  std::uint8_t held;
  std::uint8_t changed;
  std::int16_t raw_x;
  std::int16_t raw_y;
  std::int16_t start_x;
  std::int16_t start_y;
  std::int16_t position_x;
  std::int16_t position_y;
  std::uint8_t held_frames;
  std::uint8_t released_frames;
  std::int16_t previous_start_x;
  std::int16_t previous_start_y;
  std::int16_t previous_position_x;
  std::int16_t previous_position_y;
  std::uint8_t previous_held_frames;
  std::uint8_t previous_released_frames;
  std::uint8_t previous_held;
  std::uint8_t previous_changed;
  std::int16_t previous_raw_y;
  std::uint8_t unk_1E[2];
  float layout_x;
  float layout_y;
};
#pragma pack(pop)

#pragma pack(push, 2)
struct AcnlUiMtx34F005
{
  float m[3][4];
};
#pragma pack(pop)

#pragma pack(push, 2)

struct AcnlUiPoint2
{
  float x;
  float y;
};
#pragma pack(pop)

#pragma pack(push, 2)

struct AcnlUiPoint2I
{
  int x;
  int y;
};
#pragma pack(pop)

#pragma pack(push, 2)
struct AcnlUiPoint3F005
{
  float x;
  float y;
  float z;
};
#pragma pack(pop)

#pragma pack(push, 2)
struct AcnlUiRectF005
{
  float left;
  float top;
  float right;
  float bottom;
};
#pragma pack(pop)

#pragma pack(push, 4)

struct ArcResAccReader
{
  void *vptr;
  void *resource_accessor;
  void *arc_data;
  void *accessor_vptr;
  std::uint8_t unk_10[328];
  void *loaded_arc;
  std::uint8_t unk_15C[236];
};
#pragma pack(pop)

typedef std::uint32_t u32;

typedef int BOOL;

#pragma pack(push, 2)
struct BankTable
{
  void *vtbl;
  unsigned int slot_count;
  std::uint16_t used_count;
  std::int16_t last_index;
};
#pragma pack(pop)

#pragma pack(push, 2)
struct BankHandle
{
  struct BankTable *table;
  int index;
};
#pragma pack(pop)

#pragma pack(push, 2)
struct ItemSelectNameWindow
{
  void *vtbl;
  const char *name;
  std::uint8_t unk_8[4];
  unsigned int calc_fn;
  int calc_adj;
  std::uint8_t unk_14[4];
  std::uint8_t in_enter;
  std::uint8_t unk_19[3];
  void *state_table;
  int state_count;
  std::uint8_t arc_reader[584];
  void *holder;
  std::uint8_t layout[236];
  void *holder2;
  std::uint8_t unk_360[92];
  void *w_itm_nm_pane;
  std::uint8_t unk_3C0[4];
  void *base_pane;
  void *textbox;
  std::uint8_t anim_in[40];
  std::uint8_t anim_out[40];
  std::uint8_t text[196];
  float offset[3];
  std::uint8_t unk_4EC;
  std::uint8_t arc_loaded;
};
#pragma pack(pop)

#pragma pack(push, 1)

struct NwLytDrawInfoVtable
{
  void *unk_0;                          
  void *unk_4;
};
#pragma pack(pop)

#pragma pack(push, 1)

struct NwFontCharWidths
{
  std::int8_t left;                   
  std::uint8_t glyph_width;
  std::int8_t char_width;
};
#pragma pack(pop)

#pragma pack(push, 1)

struct NwFontCmap
{
  std::uint16_t first_character;     
  std::uint16_t last_character;
  std::uint16_t method;
  std::uint8_t unk_6[2];
  NwFontCmap *next;
};
#pragma pack(pop)

#pragma pack(push, 1)


struct NwFontCwdh
{
  std::uint16_t first_glyph;         
  std::uint16_t last_glyph;
  NwFontCwdh *next;
  NwFontCharWidths widths[];
};
#pragma pack(pop)

#pragma pack(push, 1)

struct NwFontTglp
{
  std::uint8_t cell_width;           
  std::uint8_t cell_height;
  std::int8_t baseline;
  std::uint8_t max_char_width;
  unsigned int sheet_bytes;
  std::uint16_t sheet_count;
  std::uint16_t sheet_format;
  std::uint16_t sheet_columns;
  std::uint16_t sheet_rows;
  std::uint16_t sheet_width;
  std::uint16_t sheet_height;
  void *sheet_data;
};
#pragma pack(pop)

#pragma pack(push, 1)

struct NwFontFinf
{
  std::uint8_t unk_0[1];             
  std::int8_t line_feed;
  std::uint16_t alternate_glyph;
  NwFontCharWidths default_widths;
  std::uint8_t encoding;
  NwFontTglp *tglp;
  NwFontCwdh *cwdh;
  NwFontCmap *cmap;
  std::uint8_t height;
  std::uint8_t width;
  std::uint8_t ascent;
  std::uint8_t unk_17[1];
};
#pragma pack(pop)

#pragma pack(push, 1)

struct NwFontGlyph
{
  void *sheet_data;                     
  NwFontCharWidths widths;
  std::uint8_t height;
  std::uint16_t sheet_width;
  std::uint16_t sheet_height;
  std::uint16_t cell_x;
  std::uint16_t cell_y;
  std::uint16_t sheet_format;
  std::uint8_t unk_12[2];
  NwFontGlyphTextureDescriptor *texture_descriptor;
};
#pragma pack(pop)

#pragma pack(push, 1)

struct NwFontResFontVtable
{
  void *unk_0;                          
  void *unk_4;
  int ( *get_width)(NwFontResFont *font);
  int ( *get_height)(NwFontResFont *font);
  void *unk_10;
  void *unk_14;
  void *unk_18;
  void *unk_1C;
  void *unk_20;
  int ( *get_line_feed)(NwFontResFont *font);
  void *unk_28;
  void *unk_2C;
  void *unk_30;
  void *unk_34;
  void *unk_38;
  void *unk_3C;
  void ( *get_glyph)(NwFontResFont *font, NwFontGlyph *glyph, std::uint16_t character);
  bool ( *has_glyph)(NwFontResFont *font, std::uint16_t character);
  int ( *get_encoding)(NwFontResFont *font);
  void *unk_4C;
  void *unk_50;
  void *unk_54;
  void ( *set_linear_filter)(NwFontResFont *font, bool at_small, bool at_large);
  void *unk_5C;
  void *unk_60;
  void *unk_64;
  int ( *get_glyph_sheet_count)(NwFontResFont *font);
};
#pragma pack(pop)

#pragma pack(push, 1)

struct NwFontResFont
{
  NwFontResFontVtable *vptr;            
  void *resource;
  NwFontFinf *font_info;
  NwFontGlyphTextureDescriptor *glyph_texture_descriptors;
  unsigned int filter_flags;
  std::uint16_t cached_character;
  std::uint16_t cached_glyph;
};
#pragma pack(pop)

#pragma pack(push, 1)

struct NwFontGlyphTextureDescriptor
{
  unsigned int texture_handle;
  NwFontResFont *font;
  unsigned int physical_address_div8;
  std::uint16_t height;
  std::uint16_t width;
  std::uint8_t gpu_format;
  std::uint8_t unk_11[3];
};
#pragma pack(pop)

#pragma pack(push, 1)

struct NwFontTextBatchGlyph
{
  float width;
  float height_delta;
  float x;
  float y;
  unsigned int top_color;
  unsigned int bottom_color;
  float u0;
  float v0;
  float u1;
  float v1;
  NwFontGlyphTextureDescriptor *texture_descriptor;
};
#pragma pack(pop)

#pragma pack(push, 1)


struct NwFontTextBatchPrefix
{
  unsigned int max_chars;               
  std::uint16_t glyph_count;
  std::uint16_t draw_glyph_limit;
  std::uint8_t built;
  std::uint8_t flags;
  std::uint8_t unk_A[2];
  std::uint8_t *glyph_bits;
  unsigned int *commands;
  unsigned int *command_buffer;
  unsigned int *aux_buffer;
  unsigned int command_words;
  unsigned int command_word_capacity;
  unsigned int first_color_command_word;
  NwFontTextBatchGlyph glyphs[];
};
#pragma pack(pop)

#pragma pack(push, 1)

struct NwLytTextWork
{
  std::uint8_t unk_0[316];           
  NwFontTextBatchPrefix *batch;
  std::uint8_t unk_140[36];
  float pane_mtx[3][4];
  std::uint8_t unk_194[336];
};
#pragma pack(pop)

#pragma pack(push, 1)

struct NwLytDrawInfo
{
  NwLytDrawInfoVtable *vptr;            
  float projection_mtx[4][4];
  float view_mtx[3][4];
  float location_adjust_scale[2];
  float global_alpha;
  NwLytTextWork *text_work;
  std::uint8_t unk_84[4];
  std::uint8_t flags;
  std::uint8_t unk_89[3];
};
#pragma pack(pop)

#pragma pack(push, 1)

struct NwLytPaneLink
{
  NwLytPaneLink *next;                  
  NwLytPaneLink *prev;
};
#pragma pack(pop)

#pragma pack(push, 1)

struct NwLytAnimationLinkList
{
  unsigned int count;
  NwLytPaneLink sentinel;
};
#pragma pack(pop)

#pragma pack(push, 1)

struct NwLytAnimationLink
{
  NwLytPaneLink link;
  NwLytAnimTransform *transform;
  std::uint16_t target_index;
  std::uint8_t disabled;
  std::uint8_t unk_F;
};
#pragma pack(pop)

struct NwLytDrawContext;

#pragma pack(push, 1)

struct NwLytPaneVtable
{
  void *unk_0;                          
  void *unk_4;
  void *unk_8;
  void *unk_C;
  void *unk_10;
  void *unk_14;
  void *unk_18;
  void *unk_1C;
  void *unk_20;
  void *unk_24;
  void *unk_28;
  void *unk_2C;
  void *unk_30;
  void ( *animate_recursive)(NwLytPane *pane, unsigned int flags);
  void ( *animate_self)(NwLytPane *pane, unsigned int flags);
  void *unk_3C;
  void *unk_40;
  void *unk_44;
  void ( *unbind_own_animations)(NwLytPane *pane, NwLytAnimTransform *transform);
  NwLytAnimationLink *( *find_animation_link)(NwLytPane *pane, NwLytAnimTransform *transform);
  void *unk_50;
  void *unk_54;
  void *unk_58;
  void ( *calculate_mtx)(NwLytPane *pane, NwLytDrawInfo *draw_info);
  void *unk_60;
  void *unk_64;
  unsigned int *( *draw_self)(NwLytPane *pane, unsigned int *cursor, NwLytDrawInfo *draw_info, NwLytDrawContext *draw_context);
  void *unk_6C;
};
#pragma pack(pop)

#pragma pack(push, 1)

struct NwLytPane
{
  NwLytPaneVtable *vptr;                
  NwLytPaneLink sibling_link;
  NwLytPane *parent;
  std::uint8_t unk_10[4];
  NwLytPaneLink children;
  NwLytAnimationLinkList animation_links;
  float translate[3];
  float rotate[3];
  float scale[2];
  float width;
  float height;
  float local_mtx[3][4];
  float global_mtx[3][4];
  std::uint8_t unk_B0[4];
  std::uint8_t alpha;
  std::uint8_t global_alpha;
  std::uint8_t base_position;
  std::uint8_t flags;
  std::uint8_t unk_B8[28];
};
#pragma pack(pop)

#pragma pack(push, 1)

struct SsysMaLayoutNodeVtable
{
  void *unk_0;
  void *unk_4;
  void ( *replay_recorded_list)(SsysMaLayoutNode *layout);
  void ( *calculate)(SsysMaLayoutNode *layout);
  bool ( *build)(SsysMaLayoutNode *layout, const char *name, void *resource_holder, unsigned int command_bytes);
  void ( *record_pane_tree)(SsysMaLayoutNode *layout);
  void ( *setup_projection_matrix)(SsysMaLayoutNode *layout);
};
#pragma pack(pop)

#pragma pack(push, 1)


struct SsysMaLayoutNode
{
  SsysMaLayoutNodeVtable *vptr;         
  SsysMaLayoutNode *prev;
  SsysMaLayoutNode *next;
  std::uint8_t priority;
  std::uint8_t unk_D[19];
  NwLytPane *root;
  std::uint8_t unk_24[4];
  float width;
  float height;
  NwLytDrawInfo draw_info;
  float inverse_view_mtx[3][4];
  std::uint8_t unk_EC[4];
  float view_eye[3];
  unsigned int animation_flags;
  unsigned int command_list_id;
  unsigned int record_offset;
  unsigned int record_bytes;
  unsigned int record_gx_offset;
  unsigned int record_gx_count;
  unsigned int replay_state_mask;
  unsigned int command_capacity_bytes;
  std::uint8_t replay_option;
  std::uint8_t record_dirty;
  std::uint8_t unk_11E[1];
  std::uint8_t projection_ready;
  std::uint8_t stereo_enabled;
  std::uint8_t projection_mode;
  std::uint8_t unk_122[18];
  unsigned int display;
  std::uint8_t unk_138[20];
};
#pragma pack(pop)

#pragma pack(push, 2)

struct LetterDragItemWindow
{
  void *vtbl;
  const char *layout_name;
  const char *attach_pane_name;
  int unk_C;
  std::uint8_t arc_reader[584];
  std::uint8_t layout_head[32];
  void *root_pane;
  std::uint8_t layout_rest[296];
  SsysMaLayoutNode *background_layout;
  UiAnim unk_anim_3A8;
  void *parent_pane;
  std::uint8_t slots[6920];
  AcnlDragIconGroupF010 slot_group;
  std::uint8_t unk_201C[280];
  std::uint8_t unk_2134[8];
  std::uint8_t state_machine[36];
  UiAnim in_anim;
  UiAnim out_anim;
  UiAnim kind_anim;
  AcnlPartsDragNodeF012 open_button;
  AcnlDragIconGroupF012 button_group;
  std::uint8_t is_open;
  std::uint8_t unk_2449[3];
};
#pragma pack(pop)

#pragma pack(push, 2)
struct ButtonActionControl
{
  void *vtbl;
  std::uint8_t unk_4[180];
  unsigned int state_fn;
  int state_adj;
  std::uint8_t unk_C0[20];
  unsigned int flags;
  std::uint8_t unk_tail[12];
};
#pragma pack(pop)

#pragma pack(push, 2)
struct ItemSelectWindow
{
  void *vtbl;
  std::uint8_t unk_4[8];
  unsigned int calc_fn;
  int calc_adj;
  int state_frame;
  std::uint8_t in_enter;
  std::uint8_t unk_19[3];
  void *state_table;
  int state_count;
  std::uint8_t unk_24[588];
  std::uint8_t layout[332];
  std::uint8_t rows[6][12];
  std::uint8_t unk_404[4];
  std::uint8_t anim_in[40];
  std::uint8_t anim_out[40];
  std::uint8_t unk_458[92];
  void *base_pane;
  void *unk_4B8;
  int result_row;
  int unk_4C0;
  int unk_4C4;
  int cancel_row;
  std::uint8_t cancelled;
  std::uint8_t unk_4CD[7];
  float pos[3];
  std::uint8_t unk_4E0[1];
  std::uint8_t hand_was_shown;
  std::uint8_t unk_4E2[1];
  std::uint8_t restore_hand_on_close;
  std::uint8_t unk_4E4[4];
  ButtonActionControl choice;
};
#pragma pack(pop)

struct script_ChoiceStandardItem
{
  AcnlItemSelectSystemPrefixF010 base;
  ItemSelectWindow select_window;
  std::uint8_t unk_rest[1468];
};

#pragma pack(push, 2)
struct BsMenuItem
{
  void *vtbl;
  std::uint8_t unk_4[36];
  void *vtbl_1;
  std::uint8_t unk_2C[120];
  void *state_vtbl;
  std::uint8_t unk_A8[8];
  unsigned int state_calc_fn;
  int state_calc_adj;
  std::uint8_t unk_B8[20];
  int selected_slot;
  int drag_target_index;
  int name_target;
  int unk_D8;
  int unk_DC;
  script_ChoiceStandardItem choice_item;
  script_ChoiceStandardItem choice_item_2;
  ItemSelectNameWindow name_window;
  std::uint8_t unk_1E96[6];
  std::uint8_t hang_on_wall;
  std::uint8_t unk_1E9D[19];
  int hole_x;
  int hole_z;
  std::uint8_t unk_1EB8[8];
  std::uint8_t item_drag_window[33520];
  AcnlDragControlPrefixF010 drag_icon_control;
  std::uint8_t unk_drag_icon_rest[112];
  LetterDragItemWindow *letter_window;
  std::uint8_t unk_A32C[8];
  std::uint8_t load_step;
  std::uint8_t unk_A335[3];
};
#pragma pack(pop)

#pragma pack(push, 2)
struct ButtonActionNode
{
  std::uint8_t unk_0[52];
  void *vt_node;
  std::uint8_t unk_38[56];
  std::uint8_t anim_a[40];
  std::uint8_t anim_b[40];
  std::uint8_t unk_C0[4];
  int shortcut;
  int index;
  unsigned int decide_se;
  std::uint8_t unk_D0[4];
  std::int16_t next_se_param;
  std::uint8_t unk_D6[1];
  std::uint8_t selected;
  std::uint8_t unk_D8;
  std::uint8_t enabled;
  std::uint8_t play_decide_se;
  std::uint8_t unk_DB;
  std::uint8_t unk_DC[4];
};
#pragma pack(pop)

#pragma pack(push, 2)
struct BsMenuMapList
{
  std::uint8_t unk_0[4];
  void *layout;
  std::uint8_t unk_8[4];
  std::uint8_t anims[6][40];
  std::uint8_t unk_FC[5736];
  void *n_icon;
  std::uint8_t row_pos[228];
  std::uint8_t unk_184C[2516];
  ButtonActionControl row_control;
  ButtonActionNode node;
  std::uint8_t unk_23E4[1364];
  void *select_band;
  std::uint8_t unk_tail[12];
};
#pragma pack(pop)

struct BsMenuRoomLightSwitch_T022
{
  void *vtable;
  std::uint8_t unknown_004[52];
  std::uint8_t roomLightLayout[332]; 
  std::uint8_t unknown_184[752];
  void *angleGuidePane;                 
};

struct BsShadowMapCommandEntry
{
  unsigned int *commands;
  unsigned int word_count;
};

#pragma pack(push, 1)

struct CameraViewPrefix
{
  std::uint8_t unk_0[164];
  float view_pass1024[3][4];
  std::uint8_t unk_D4[112];
  float view_other_pass[3][4];
};
#pragma pack(pop)

struct CellPhoneKeyCycle
{
  std::uint8_t unk_0[4];
  std::uint16_t chars[16];
  int char_count;
  int position;
};

typedef std::uint8_t u8;

#pragma pack(push, 4)

struct CommonScrollBar
{
  void *vptr;                           
  ArcResAccReader arc_reader;           
  SsysMaLayoutNode layout;              
  UiAnim select_anim;                   
  UiAnim touch_anim;                    
  UiAnim kind_anim;                     
  UiAnim ng_anim;                       
  std::uint8_t unk_438[704];
  std::uint8_t input_disabled;       
  std::uint8_t unk_6F9[1];
  std::uint8_t drag_active;          
  std::uint8_t drag_blocked_this_frame; 
  std::uint8_t unk_6FC[32];
  int top_row;                          
  int max_top_row;                      
  float row_offset;                     
  std::uint8_t unk_728[28];
  std::uint8_t input_mode;           
  std::uint8_t unk_745[3];
  float row_pitch;                      
  unsigned int row_limit;               
  unsigned int item_count;              
  std::uint8_t unk_754[12];
  void *callback_context;               
  NwLytPane *knob_pane;                 
  std::uint8_t unk_768[32];
  NwLytPane *all_pane;                  
  std::uint8_t unk_78C[12];
};
#pragma pack(pop)

#pragma pack(push, 2)

struct DragIconGroupSetupParams
{
  ArcResAccReader *select_arc;
  SsysMaLayoutNode *layout;
  void *pane;
  unsigned int unk_C;
  const char *select_anim_name;
  ArcResAccReader *anim_arc;
  const char *anim_names[5];
};
#pragma pack(pop)

#pragma pack(push, 2)
struct DropData
{
  struct ItemID ItemToReplace;
  struct ItemID ItemToPlace;
  struct ItemID ItemToShow;
  std::uint8_t wX;
  std::uint8_t wY;
  std::uint8_t DropType;
  std::uint8_t State;
  std::uint8_t Slot;
  std::uint8_t Flags;
};
#pragma pack(pop)

#pragma pack(push, 2)
struct FgobjDrawFuncPmf
{
  void *fn;
  int adj;
};
#pragma pack(pop)

#pragma pack(push, 2)
struct FgobjObject
{
  std::uint8_t unk_0[8];
  struct FgobjObject *next;
  std::uint8_t unk_C[28];
  int cell_x;
  int cell_z;
  std::uint8_t unk_30[44];
  void *node;
  std::uint8_t unk_60[24];
  void *pre_draw_fn;
  std::uint8_t unk_7C[140];
  void *body;
  std::uint8_t unk_10C[17];
  std::uint8_t draw_func_index;
};
#pragma pack(pop)

#pragma pack(push, 2)
struct GfxCamera
{
  std::uint8_t unk_0[328];
  float view[3][4];
  std::uint8_t unk_178[48];
  float projection[4][4];
};
#pragma pack(pop)

#pragma pack(push, 2)
struct GfxRenderContext
{
  std::uint8_t unk_0[8];
  void *unk_8;                          
  std::uint8_t unk_C[16];
  int unk_1C;                           
  void *material;                       
  void *prev_material;                  
  struct GfxCamera *camera;
  std::uint8_t unk_2C[20];
  std::uint8_t light_state[96];
  void *fog;
  void *unk_A4;
  std::uint8_t unk_A8[16];
  int unk_B8;
  std::uint8_t unk_BC[68];
  unsigned int state_keys[11];
};
#pragma pack(pop)

#pragma pack(push, 2)
struct GohanNativeDate
{
  int year;
  std::uint8_t month;
  std::uint8_t day;
  std::uint8_t weekday;
  std::uint8_t hour;
  std::uint8_t minute;
  std::uint8_t second;
  std::uint16_t millis;
};
#pragma pack(pop)

#pragma pack(push, 4)

struct InstSelect8
{
  void *vptr;                           
  std::uint8_t unk_4[40];
  SsysMaLayoutNode layout;              
  UiAnim enter_anim;                    
  UiAnim leave_anim;                    
  std::uint8_t unk_1C8[80];
  NwLytPane *frame_pane;                
  void *row_messages;                   
  void *row_layouts;                    
  CommonScrollBar scroll_bar;           
  std::uint8_t scroll_kind;          
  std::uint8_t unk_9BD[3];
  int row_count;                        
  int item_count;                       
  unsigned int text_capacity;           
  float row_pitch;                      
  std::uint8_t animation_active;     
  std::uint8_t input_disabled;       
  std::uint8_t unk_9D2[42];
  void *row_nodes;                      
  std::uint8_t unk_A00[228];
  NwLytPane *selection_pane;            
  int selected_index;                   
  std::uint8_t unk_AEC[2016];
};
#pragma pack(pop)

enum MenuFlags : std::uint32_t
{
  MenuFlags_MapEnterStarted = 0x1,
  MenuFlags_MapEnterDone = 0x2,
  MenuFlags_MapOutDone = 0x4,
  MenuFlags_EnterStarted = 0x8,
  MenuFlags_EnterDone = 0x10,
  MenuFlags_CloseRequested = 0x20,
};
static_assert(sizeof(MenuFlags) == 4);

#pragma pack(push, 1)

struct NwFontCmapScanPair
{
  std::uint16_t character;
  std::uint16_t glyph;
};
#pragma pack(pop)

#pragma pack(push, 1)

struct NwFontCmapScanPrefix
{
  NwFontCmap cmap;
  std::uint16_t pair_count;
  NwFontCmapScanPair pairs[];
};
#pragma pack(pop)

#pragma pack(push, 1)

struct NwFontTagProcessorVtable
{
  void *unk_0;                          
  void *unk_4;
  int ( *process)(NwFontTagProcessor *processor, std::uint16_t character, void *context);
  int ( *calc_rect)(NwFontTagProcessor *processor, float *rectangle, std::uint16_t character, void *context);
};
#pragma pack(pop)

#pragma pack(push, 1)

struct NwFontTagProcessor
{
  NwFontTagProcessorVtable *vptr;       
};
#pragma pack(pop)

#pragma pack(push, 4)

struct NwFontTextWriter
{
  std::uint8_t unk_0[36];
  float scale_x;                        
  float scale_y;                        
  std::uint8_t unk_2C[16];
  void *font;                           
  std::uint8_t unk_40[12];
  float width_limit;                    
  float char_spacing;                   
  float line_spacing;                   
  std::uint8_t unk_58[4];
  unsigned int draw_flags;              
  NwFontTagProcessor *tag_processor;    
};
#pragma pack(pop)

#pragma pack(push, 1)

struct NwLytAlphaCompare
{
  std::uint8_t compare_function;
  std::uint8_t unk_1[3];
  float reference;
};
#pragma pack(pop)

#pragma pack(push, 1)

struct NwLytBlendMode
{
  std::uint8_t operation;
  std::uint8_t source_factor;
  std::uint8_t destination_factor;
  std::uint8_t logical_operation;
};
#pragma pack(pop)

#pragma pack(push, 1)

struct NwLytDrawer
{
  std::uint8_t unk_0[4];             
};
#pragma pack(pop)

#pragma pack(push, 1)

struct NwLytMaterialVtable
{
  void *unk_0;                          
  void *unk_4;
  void *unk_8;
  void ( *unbind_animation)(NwLytMaterial *material, NwLytAnimTransform *transform);
  void *unk_10;
  void ( *animate)(NwLytMaterial *material);
  void *unk_18;
  void *unk_1C;
  void *unk_20;
  void *unk_24;
  void *unk_28;
};
#pragma pack(pop)

#pragma pack(push, 1)

struct NwLytTexMap
{
  std::uint8_t unk_0[4];
  unsigned int texture_address;
  std::uint16_t image_width;
  std::uint16_t image_height;
  std::uint16_t texture_width;
  std::uint16_t texture_height;
  unsigned int sampler_bits;
  unsigned int gpu_sampler_bits;
  unsigned int gpu_dimensions;
  unsigned int gpu_format;
};
#pragma pack(pop)

#pragma pack(push, 1)


struct NwLytMaterial
{
  NwLytMaterialVtable *vptr;            
  NwLytAnimationLinkList animation_links;
  unsigned int colors[7];
  unsigned int capacity_bits;
  unsigned int count_bits;
  NwLytTexMap *variable_data;
  std::uint8_t unk_38[21];
  std::uint8_t flags;
  std::uint8_t unk_4E[2];
};
#pragma pack(pop)

enum NwLytMaterialCountMask : std::uint32_t
{
  NwLytMaterialCountMask_TexMaps = 0x3,
  NwLytMaterialCountMask_TexSrts = 0xC,
  NwLytMaterialCountMask_TexCoordGens = 0x30,
  NwLytMaterialCountMask_TevStages = 0x1C0,
  NwLytMaterialCountMask_AlphaCompare = 0x200,
  NwLytMaterialCountMask_BlendMode = 0x400,
};
static_assert(sizeof(NwLytMaterialCountMask) == 4);

#pragma pack(push, 1)

struct NwLytTexCoordQuad
{
  float coordinates[4][2];              
};
#pragma pack(pop)

#pragma pack(push, 1)

struct NwLytPicture
{
  NwLytPane pane;                       
  std::uint8_t uv_calculated;
  std::uint8_t unk_D5[3];
  unsigned int uv_output_count;
  float uv_output[6][4];
  NwLytMaterial *material;
  unsigned int vertex_colors[4];
  std::uint8_t tex_coord_capacity;
  std::uint8_t tex_coord_count;
  std::uint8_t unk_152[2];
  NwLytTexCoordQuad *tex_coords;
};
#pragma pack(pop)

#pragma pack(push, 1)

struct NwLytPictureVtable
{
  NwLytPaneVtable pane;                 
  void *unk_70;
  void *unk_74;
};
#pragma pack(pop)

#pragma pack(push, 1)

struct NwLytTevStage
{
  unsigned int unk_0;
  unsigned int unk_4;
  unsigned int unk_8;
};
#pragma pack(pop)

#pragma pack(push, 1)

struct NwLytTexCoordGen
{
  std::uint8_t unk_0;
  std::uint8_t coordinate_set;
  std::uint8_t unk_2[2];
};
#pragma pack(pop)

#pragma pack(push, 1)

struct NwLytTexSrt
{
  float translate[2];
  float rotate;
  float scale[2];
};
#pragma pack(pop)

#pragma pack(push, 1)

struct NwLytTextBox
{
  NwLytPane pane;                       
  std::uint16_t *string;
  unsigned int top_color;
  unsigned int bottom_color;
  NwFontResFont *font;
  float font_width;
  float font_height;
  float line_space;
  float char_space;
  NwFontTagProcessor *tag_processor;
  std::uint16_t string_buffer_bytes;
  std::uint16_t string_length;
  std::uint8_t text_position;
  std::uint8_t text_alignment;
  std::uint8_t dirty;
  std::uint8_t unk_FF[1];
  NwLytMaterial *material;
  NwFontTextBatchPrefix *batch;
};
#pragma pack(pop)

#pragma pack(push, 1)

struct NwLytTextBoxVtable
{
  NwLytPaneVtable pane;                 
  void ( *alloc_string_buffer)(NwLytTextBox *textbox, unsigned int max_chars, unsigned int flags);
  void ( *free_string_buffer)(NwLytTextBox *textbox);
  void *unk_78;
  void *unk_7C;
};
#pragma pack(pop)

#pragma pack(push, 2)
struct PlayerFaceSlot
{
  std::uint8_t unk_0[20];
  std::uint8_t loader[264];
};
#pragma pack(pop)

#pragma pack(push, 2)
struct PlayerHeadSlot
{
  std::uint8_t unk_0[36];
  std::uint8_t swap_count;           
  std::uint8_t unk_25[3];
  std::uint8_t loading_key[20];      
  std::uint8_t loading;              
  std::int8_t defer_flag;             
  std::uint8_t load_result;          
  std::uint8_t unk_3F;
  std::uint8_t loaded_keys[2][20];
  std::uint8_t unk_68[564];
  struct PlayerFaceSlot *face_slot_a;   
  struct PlayerFaceSlot *face_slot_b;   
  std::uint8_t unk_2A4[628];
};
#pragma pack(pop)

#pragma pack(push, 4)
struct PlayerModel
{
  void *vtbl;
  std::uint8_t unk_4[116];
  std::uint8_t body_node[204];
  struct BankHandle body;
  struct BankHandle face_a;
  struct BankHandle face_b;
  struct BankHandle head;
  struct BankHandle part_356;
  struct BankHandle part_364;
  struct BankHandle part_372;
  struct BankHandle part_380;
  struct BankHandle part_388;
  struct BankHandle part_396;
  struct BankHandle part_404;
  struct BankHandle part_412;
  struct BankHandle part_420;
  struct BankHandle part_428;
  struct BankHandle part_436;
  std::uint8_t unk_1BC[4];
  int tan;                              
  struct PlayerLookRecord *look;
  std::uint8_t state_flags;          
  std::uint8_t unk_1C9[55];
  struct ItemID outfit[8];
  std::uint8_t unk_220[4];
  std::uint8_t hair_style;
  std::uint8_t unk_225[3];
  unsigned int hair_color;
  unsigned int eye_color;
  std::uint8_t unk_230[12];
  float unk_23C;
  float unk_240;
  std::uint8_t unk_244[44];
};
#pragma pack(pop)

#pragma pack(push, 2)
struct PlayerPartBanks
{
  struct BankTable body;
  std::uint8_t unk_C[144];
  struct BankTable face;
  std::uint8_t unk_A8[3980];
  struct BankTable head;
  std::uint8_t unk_1040[9132];
  struct BankTable bank_13292;
  std::uint8_t unk_33F8[8376];
  struct BankTable bank_21680;
  std::uint8_t unk_54BC[8656];
  struct BankTable bank_30348;
  std::uint8_t unk_7698[8656];
  struct BankTable bank_39016;
  std::uint8_t unk_9874[8348];
  struct BankTable bank_47376;
  std::uint8_t unk_B91C[4484];
  struct BankTable bank_51872;
  std::uint8_t unk_CAAC[8740];
  struct BankTable bank_60624;
  std::uint8_t unk_ECDC[15516];
  struct BankTable bank_76152;
  std::uint8_t unk_12984[284];
  struct BankTable bank_76448;
};
#pragma pack(pop)

#pragma pack(push, 2)
struct RoomCameraInterpolation16
{
  float parameter0;
  float duration;
  float parameter2;
  float parameter3;
};
#pragma pack(pop)

#pragma pack(push, 2)
struct RoomCameraProfile20
{
  float x;
  float y;
  float z;
  float distance;
  std::uint16_t polar;
  std::uint16_t yaw;
};
#pragma pack(pop)

#pragma pack(push, 1)

struct ScriptWordFix38
{
  void *vptr;
  std::uint16_t *buffer;
  unsigned int capacity;
  std::uint8_t unk_C[12];
  std::uint16_t text[38];
};
#pragma pack(pop)

#pragma pack(push, 2)

struct SeadControllerBasePrefix
{
  void *vtable;
  unsigned int pressed;
  unsigned int released;
  unsigned int repeat;
  unsigned int pointer_flags;           
  AcnlUiPoint2I pixel_int;
  AcnlUiPoint2 pointer_min;
  AcnlUiPoint2 pointer_max;
  unsigned int held_frames[32];
  std::uint8_t repeat_delay[32];
  std::uint8_t repeat_interval[32];
  float axis0_press_threshold;
  float axis1_press_threshold;
  float axis0_release_threshold;
  float axis1_release_threshold;
  int button_count;
  int axis0_bit;
  int axis1_bit;
  int pointer_bit;
  unsigned int idle_frames;
  unsigned int held;
  AcnlUiPoint2 pixel_float;
  AcnlUiPoint2 axis0;
  AcnlUiPoint2 axis1;
  float unk_12C[2];
};
#pragma pack(pop)

#pragma pack(push, 2)

struct SeadOffsetList
{
  void *prev;
  void *next;
  unsigned int count;
  unsigned int offset;
};
#pragma pack(pop)

#pragma pack(push, 2)

struct SeadControllerPrefix
{
  SeadControllerBasePrefix base;
  std::uint8_t unk_134;
  std::uint8_t unk_135[3];
  void *manager;
  SeadOffsetList addons;
  SeadOffsetList wrappers;
};
#pragma pack(pop)

#pragma pack(push, 1)

struct SeadControllerMgrPrefix
{
  std::uint8_t unk_0[208];
  unsigned int controller_count;
  std::uint8_t unk_D4[4];
  SeadControllerPrefix **controllers;
};
#pragma pack(pop)

#pragma pack(push, 2)

struct SeadControllerWrapperPrefix
{
  SeadControllerBasePrefix base;
  std::uint8_t unk_134[16];
  SeadControllerPrefix *source;
  std::uint8_t enabled;
  std::uint8_t unk_149[43];
  std::uint8_t source_bit_index[32];
};
#pragma pack(pop)

struct SeadCtrControllerVtable
{
  void *unk_0;                          
  void *unk_4;
  void *unk_8;
  void *unk_C;
  int ( *calc)(SeadControllerPrefix *controller);
  void *unk_14;
  void *( *update_from_device)(SeadControllerPrefix *controller);
  void *unk_1C;
  void *unk_20;
};

#pragma pack(push, 1)

struct SeadExpHeapBlock
{
  SeadExpHeapBlock *prev;               
  SeadExpHeapBlock *next;
  std::uint8_t unk_8[2];
  std::uint16_t alignment_offset;
  unsigned int payload_bytes;
};
#pragma pack(pop)

#pragma pack(push, 1)

struct SeadExpHeapList
{
  SeadExpHeapBlock *tail_link;          
  SeadExpHeapBlock *head_link;
  unsigned int count;
  int link_offset;
};
#pragma pack(pop)

#pragma pack(push, 1)

struct SeadExpHeapVtable
{
  void *unk_0;                          
  void *unk_4;
  void *unk_8;
  void *unk_C;
  void *unk_10;
  void *unk_14;
  void *( *try_alloc)(SeadExpHeapPrefix *heap, unsigned int bytes, int alignment);
  void ( *free)(SeadExpHeapPrefix *heap, void *pointer);
  void *unk_20;
  void *unk_24;
  void *unk_28;
  void *unk_2C;
  void *unk_30;
  void *unk_34;
  void *unk_38;
  unsigned int ( *get_free_size)(SeadExpHeapPrefix *heap);
  unsigned int ( *get_max_allocatable_size)(SeadExpHeapPrefix *heap, int alignment);
  void *unk_44;
  void *unk_48;
  void *unk_4C;
  void *unk_50;
  void *unk_54;
  void *unk_58;
  void *unk_5C;
  void *unk_60;
  void *unk_64;
  void *unk_68;
};
#pragma pack(pop)

#pragma pack(push, 1)

struct SeadExpHeapPrefix
{
  SeadExpHeapVtable *vptr;              
  std::uint8_t unk_4[116];
  SeadExpHeapList free_blocks;
  SeadExpHeapList used_blocks;
};
#pragma pack(pop)

#pragma pack(push, 2)

struct SoundMgr
{
  std::uint8_t unk_0[3092];
  void *sound_handles[18];
  std::uint8_t ready;
  std::uint8_t suspended;
  std::uint8_t unk_C5E[2];
  unsigned int mute_flags;
  unsigned int player_mute_flags[18];
  std::uint8_t unk_CAC[312];
};
#pragma pack(pop)

#pragma pack(push, 1)

struct SsysMaAllocatorVtable
{
  void *unk_0;                          
  void *unk_4;
  void *( *alloc)(SsysMaAllocator *allocator, unsigned int bytes, int alignment);
  void ( *free)(SsysMaAllocator *allocator, void *pointer);
};
#pragma pack(pop)

#pragma pack(push, 1)

struct SsysMaAllocator
{
  SsysMaAllocatorVtable *vptr;          
  SeadExpHeapPrefix *heap;
};
#pragma pack(pop)

#pragma pack(push, 1)

struct SsysMaLayoutList
{
  std::uint8_t unk_0[4];             
  SsysMaLayoutNode *head;
  SsysMaLayoutNode *tail;
};
#pragma pack(pop)

#pragma pack(push, 1)

struct SsysMaLayoutMgr
{
  std::uint8_t unk_0[4];             
  SsysMaLayoutList top;
  SsysMaLayoutList bottom;
  NwLytTextWork text_work;
  std::uint8_t unk_300[100];
  NwLytDrawer drawer;
};
#pragma pack(pop)

struct T022_GraphicMemoryMgrPrefix
{
  void *vtable;
  unsigned int reserved04;
  void *defaultFcramHeap;
  void *rootVramA;
  void *rootVramB;
  void *commandHeap;
  void *vramAHeap;
  void *vramBHeap;
};

#pragma pack(push, 2)
struct T022_ModelHolderPrefix
{
  unsigned int vtable;
  unsigned int node;
};
#pragma pack(pop)

#pragma pack(push, 2)
struct T022_RoomWallPartPrefix
{
  std::uint8_t unknown0[12];
  T022_ModelHolderPrefix model;
  std::uint8_t unknown1[44];
};
#pragma pack(pop)

#pragma pack(push, 2)
struct T022_RoomViewSurfacePrefix
{
  unsigned int vtable;
  std::uint8_t unknown0[14384];
  T022_ModelHolderPrefix floorModel;
  std::uint8_t unknown1[672];
  T022_RoomWallPartPrefix wallParts[4];
};
#pragma pack(pop)

enum TextInputConstraintFlags : std::uint32_t
{
  TextInputConstraint_FilterNumericCharacters = 0x1,
  TextInputConstraint_CheckNumericCountOnSubmit = 0x20,
};
static_assert(sizeof(TextInputConstraintFlags) == 4);

struct TextManager
{
  void *vtbl;
  std::uint8_t unk_4[4];
  int length;
  int max_length;
  std::uint16_t *buffer;
  int cursor;
  int unk_18;
  std::uint8_t unk_1C[8];
  int romaji_pending;
  int romaji_commit_extra;
  std::uint8_t unk_2C[88];
  CellPhoneKeyCycle *cellphone_key;
  std::uint8_t unk_88[24];
};

// プロトタイプ未設定
inline constexpr std::uintptr_t HeapAllocator_Ctor_addr = 0x005667E8;

// プロトタイプ未設定
inline constexpr std::uintptr_t Heap_CreateNamed_0_addr = 0x0031785C;

// プロトタイプ未設定
inline constexpr std::uintptr_t HeapAllocator_DestroyHeap_addr = 0x002F73F4;

// プロトタイプ未設定
inline constexpr std::uintptr_t G3dResHolder_Ctor_addr = 0x004ED860;

// プロトタイプ未設定
inline constexpr std::uintptr_t G3dResHolder_RequestLoad_addr = 0x00317920;

// プロトタイプ未設定
inline constexpr std::uintptr_t G3dResHolder_Setup_addr = 0x00317958;

// プロトタイプ未設定
inline constexpr std::uintptr_t G3dResHolder_Dtor_addr = 0x00317CFC;

// プロトタイプ未設定
inline constexpr std::uintptr_t G3dResource_FindModelByName_addr = 0x004A5F20;

// プロトタイプ未設定
inline constexpr std::uintptr_t g3d_SkeletalModel_Ctor_addr = 0x004ED008;

// プロトタイプ未設定
inline constexpr std::uintptr_t ModelInstance_Create_addr = 0x004F048C;

// プロトタイプ未設定
inline constexpr std::uintptr_t ModelInstance_Destroy_addr = 0x004F053C;

// プロトタイプ未設定
inline constexpr std::uintptr_t g3d_MaterialAnim_Ctor_addr = 0x004EBE4C;

// プロトタイプ未設定
inline constexpr std::uintptr_t g3d_MaterialAnim_BuildFromRes_addr = 0x004EBC14;

// プロトタイプ未設定
inline constexpr std::uintptr_t g3d_MaterialAnim_ReleaseBuilt_addr = 0x004EBDF8;

// プロトタイプ未設定
inline constexpr std::uintptr_t ModelInstance_BindAnimSlot_addr = 0x004F0300;

// プロトタイプ未設定
inline constexpr std::uintptr_t ModelInstance_EvaluateAndApplyAnims_addr = 0x004F0560;

using Anim_SetRate_t = void (*)(void *anim, float rate);
inline constexpr std::uintptr_t Anim_SetRate_addr = 0x004EDC74;

// プロトタイプ未設定
inline constexpr std::uintptr_t Anim_SetFrame_addr = 0x004EDC98;

// プロトタイプ未設定
inline constexpr std::uintptr_t g3d_FuncNode_Create_addr = 0x004EFFB4;

// プロトタイプ未設定
inline constexpr std::uintptr_t g3d_FuncNode_SetCallbacks_addr = 0x004EFF58;

// プロトタイプ未設定
inline constexpr std::uintptr_t SceneNodeHolder_Destroy_addr = 0x004ED668;

// プロトタイプ未設定
inline constexpr std::uintptr_t TransformNodeHolder_SetMatrix3x4_addr = 0x004ED794;

// プロトタイプ未設定
inline constexpr std::uintptr_t TransformNodeHolder_UpdateWorldAndSkeleton_addr = 0x004ECFEC;

// プロトタイプ未設定
inline constexpr std::uintptr_t fgobj_Object_SetModelView_addr = 0x0058F984;

// プロトタイプ未設定
inline constexpr std::uintptr_t gfx_DrawMesh_addr = 0x0048D26C;

// プロトタイプ未設定
inline constexpr std::uintptr_t Field_GetGroundHeightAtWorld_addr = 0x006C69C0;

// プロトタイプ未設定
inline constexpr std::uintptr_t FieldPosition_ToRenderSpace_addr = 0x0052CDD8;

// プロトタイプ未設定
inline constexpr std::uintptr_t Matrix3x4_AppendRotationX16_addr = 0x0056689C;

// プロトタイプ未設定
inline constexpr std::uintptr_t fgobj_DrawCallbackLayer0_addr = 0x0059A900;

// プロトタイプ未設定
inline constexpr std::uintptr_t fgobj_DrawCallbackLayer1_addr = 0x0059BFEC;

// プロトタイプ未設定
inline constexpr std::uintptr_t fgobj_DrawList_addr = 0x0059A918;

using Scene_SubmitNode_t = int (*)(void *nodeHolder, int sceneIndex);
inline constexpr std::uintptr_t Scene_SubmitNode_addr = 0x004ED630;

using SsysMaLayoutNode_FindPicture_t = NwLytPicture * (*)(SsysMaLayoutNode *node, const char *name);
inline constexpr std::uintptr_t SsysMaLayoutNode_FindPicture_addr = 0x00567E44;

using nwlyt_TexMap_UpdateGpuRegs_t = NwLytTexMap * (*)(NwLytTexMap *tex_map);
inline constexpr std::uintptr_t nwlyt_TexMap_UpdateGpuRegs_addr = 0x004B9830;

using vc_LOADICON_t = int (*)(void *icon_grid, unsigned int slot);
inline constexpr std::uintptr_t vc_LOADICON_addr = 0x0026DB1C;

// プロトタイプ未設定
inline constexpr std::uintptr_t Item_IsEmpty_addr = 0x002FCB24;

// プロトタイプ未設定
inline constexpr std::uintptr_t Inventory_FindEmptySlot_addr = 0x00723604;

using Inventory_GetSlot_t = struct ItemID * (*)(void *inventory, unsigned int slot, std::uint8_t *out_flag, unsigned int fallback);
inline constexpr std::uintptr_t Inventory_GetSlot_addr = 0x00723878;

// プロトタイプ未設定
inline constexpr std::uintptr_t ItemName_ResolvePhrase_addr = 0x0056D274;

using script_WordRes_Ctor_t = void * (*)(void *self, const std::uint16_t *text);
inline constexpr std::uintptr_t script_WordRes_Ctor_addr = 0x005FC344;

using vc_A_GETONLINEPLAYERINDEX_t = int (*)();
inline constexpr std::uintptr_t vc_A_GETONLINEPLAYERINDEX_addr = 0x00305F6C;

// プロトタイプ未設定
inline constexpr std::uintptr_t vc_PLAYERINSTANCE_addr = 0x005C27D8;

// プロトタイプ未設定
inline constexpr std::uintptr_t vc_WORLDCOORDS_addr = 0x005BFCE4;

// プロトタイプ未設定
inline constexpr std::uintptr_t Actor_SetState_addr = 0x0064C688;

using Player_CopyStatePacketForEdit_t = std::uint8_t * (*)(void *actor);
inline constexpr std::uintptr_t Player_CopyStatePacketForEdit_addr = 0x006561F0;

using StatePacket_PackXZ_t = void (*)(std::int16_t *packed_xz, const float *xyz);
inline constexpr std::uintptr_t StatePacket_PackXZ_addr = 0x005D3504;

// プロトタイプ未設定
inline constexpr std::uintptr_t PlayerState_FaintEnter_addr = 0x00676284;

// プロトタイプ未設定
inline constexpr std::uintptr_t Field_SetItemAtWorldXY_addr = 0x002FC950;

// プロトタイプ未設定
inline constexpr std::uintptr_t Field_GetItemAtXY_addr = 0x002FEE38;

// プロトタイプ未設定
inline constexpr std::uintptr_t Field_GrowUpWiltBushSapling_addr = 0x003159A5;

// プロトタイプ未設定
inline constexpr std::uintptr_t Field_GrowUpWiltSapling_addr = 0x00315A11;

// プロトタイプ未設定
inline constexpr std::uintptr_t Field_GrowUpWiltSaplingToItem3_addr = 0x00316345;

// プロトタイプ未設定
inline constexpr std::uintptr_t Field_GrowUpWiltSaplingToItem4_addr = 0x003163C5;

using Save_GetCurrentPlayer_t = AcnlPlayerSave * (*)();
inline constexpr std::uintptr_t Save_GetCurrentPlayer_addr = 0x002FB900;

// プロトタイプ未設定
inline constexpr std::uintptr_t vc_D_GARDEN_addr = 0x002FB354;

using PlayerSave_GetSlotIndex_t = int (*)(const void *player_array, const void *player_save);
inline constexpr std::uintptr_t PlayerSave_GetSlotIndex_addr = 0x00309F18;

// プロトタイプ未設定
inline constexpr std::uintptr_t vc_ROOMDAT_addr = 0x00308110;

using Villager_RunDailyUpdateOnce_t = void (*)();
inline constexpr std::uintptr_t Villager_RunDailyUpdateOnce_addr = 0x0030C994;

using Room_UseExit_t = int (*)(void *room_mgr, unsigned int exit_index, int transition_arg0, int transition_arg1, int transition_arg2, int transition_arg3);
inline constexpr std::uintptr_t Room_UseExit_addr = 0x005B464C;

// プロトタイプ未設定
inline constexpr std::uintptr_t Effect_DigDirt_addr = 0x00762274;

// プロトタイプ未設定
inline constexpr std::uintptr_t Effect_ScoopScrape_addr = 0x0066F584;

using FieldObj_FellObject_t = int (*)(void *a1, void *ItemToPlace, int X, int Y, int a5, int kind, int fx);
inline constexpr std::uintptr_t FieldObj_FellObject_addr = 0x0059A0B4;

// プロトタイプ未設定
inline constexpr std::uintptr_t FieldObj_SpawnActor_addr = 0x00599308;

// プロトタイプ未設定
inline constexpr std::uintptr_t Field_MarkDirty_addr = 0x0059DA7C;

// プロトタイプ未設定
inline constexpr std::uintptr_t Field_SetItemAt_addr = 0x00168E08;

// プロトタイプ未設定
inline constexpr std::uintptr_t Field_XYToWorld_addr = 0x006A68E4;

// プロトタイプ未設定
inline constexpr std::uintptr_t Item_InitWithId_addr = 0x002FCBB4;

// プロトタイプ未設定
inline constexpr std::uintptr_t Player_BeginFieldObjAction_addr = 0x00595A8C;

using Save_DecryptValue_t = unsigned int (*)(const AcnlEncryptedValueF010 *value);
inline constexpr std::uintptr_t Save_DecryptValue_addr = 0x00303530;

using Save_EncryptValue_t = unsigned int (*)(AcnlEncryptedValueF010 *value, unsigned int plaintext);
inline constexpr std::uintptr_t Save_EncryptValue_addr = 0x00303404;

using Save_GetPlayerByOnlineSlot_t = AcnlPlayerSave * (*)(unsigned int online_slot);
inline constexpr std::uintptr_t Save_GetPlayerByOnlineSlot_addr = 0x002FEB60;

using GpuCmd_GetProperty_t = void (*)(unsigned int property, unsigned int *output);
inline constexpr std::uintptr_t GpuCmd_GetProperty_addr = 0x00127EDC;

using GpuCmd_CreateLists_t = void (*)(int count, unsigned int *ids);
inline constexpr std::uintptr_t GpuCmd_CreateLists_addr = 0x00121B34;

using GpuCmd_SelectList_t = void (*)(unsigned int id);
inline constexpr std::uintptr_t GpuCmd_SelectList_addr = 0x001216BC;

using GpuCmd_AllocateListStorage_t = void (*)(unsigned int command_bytes, int gx_capacity);
inline constexpr std::uintptr_t GpuCmd_AllocateListStorage_addr = 0x00121988;

using GpuCmd_DestroyLists_t = void (*)(int count, const unsigned int *ids);
inline constexpr std::uintptr_t GpuCmd_DestroyLists_addr = 0x00127D98;

using ssys_ma_Allocator_Alloc_t = void * (*)(SsysMaAllocator *allocator, unsigned int bytes, int alignment);
inline constexpr std::uintptr_t ssys_ma_Allocator_Alloc_addr = 0x00569B54;

using ssys_ma_Allocator_Free_t = void (*)(SsysMaAllocator *allocator, void *pointer);
inline constexpr std::uintptr_t ssys_ma_Allocator_Free_addr = 0x00569B44;

using ssys_ma_lyt_Layout_RecordPaneTree_t = void (*)(SsysMaLayoutNode *layout);
inline constexpr std::uintptr_t ssys_ma_lyt_Layout_RecordPaneTree_addr = 0x005686D4;

using ssys_ma_lyt_Layout_ReplayRecordedList_t = void (*)(SsysMaLayoutNode *layout);
inline constexpr std::uintptr_t ssys_ma_lyt_Layout_ReplayRecordedList_addr = 0x005682DC;

using ssys_ma_lyt_Layout_SetupProjectionMatrix_t = void (*)(SsysMaLayoutNode *layout);
inline constexpr std::uintptr_t ssys_ma_lyt_Layout_SetupProjectionMatrix_addr = 0x00567BC0;

using ssys_ma_lyt_LayoutMgr_AddLayout_t = void (*)(SsysMaLayoutMgr *manager, SsysMaLayoutNode *layout, unsigned int screen);
inline constexpr std::uintptr_t ssys_ma_lyt_LayoutMgr_AddLayout_addr = 0x0056928C;

using nwfont_TextBatch_Init_t = NwFontTextBatchPrefix * (*)(NwFontTextBatchPrefix *batch, unsigned int max_chars);
inline constexpr std::uintptr_t nwfont_TextBatch_Init_addr = 0x004D76BC;

using nwlyt_TextBox_CalcDrawBufferBytes_t = unsigned int (*)(unsigned int max_chars);
inline constexpr std::uintptr_t nwlyt_TextBox_CalcDrawBufferBytes_addr = 0x004D5480;

using nwlyt_Picture_DrawToCommandList_t = unsigned int * (*)(NwLytPicture *picture, unsigned int *cursor, NwLytDrawInfo *draw_info, NwLytDrawContext *draw_context);
inline constexpr std::uintptr_t nwlyt_Picture_DrawToCommandList_addr = 0x0073CB58;

// プロトタイプ未設定
inline constexpr std::uintptr_t DrawCtx_FlushBatch_addr = 0x004B8360;

using BsMenuTab_WaitChatEndUpdate_t = void (*)(void *self);
inline constexpr std::uintptr_t BsMenuTab_WaitChatEndUpdate_addr = 0x006D5510;

using ChatWindow_ConsumeInputResult_t = int (*)(void *self);
inline constexpr std::uintptr_t ChatWindow_ConsumeInputResult_addr = 0x00193764;

using BsSkb_Wait_Calc_t = int (*)(void *self);
inline constexpr std::uintptr_t BsSkb_Wait_Calc_addr = 0x0057B778;

using BsMenuTab_ConsumeCommand_t = void (*)(void *tabs);
inline constexpr std::uintptr_t BsMenuTab_ConsumeCommand_addr = 0x006D3F04;

using BsMenuTab_TabSelectUpdate_t = void (*)(void *tabs);
inline constexpr std::uintptr_t BsMenuTab_TabSelectUpdate_addr = 0x006D474C;

using BsMenuTab_MenuOutUpdate_t = void (*)(void *tabs);
inline constexpr std::uintptr_t BsMenuTab_MenuOutUpdate_addr = 0x006D4E5C;

using BsMenuMgr_ProcessMapCommand_t = void (*)(void *manager);
inline constexpr std::uintptr_t BsMenuMgr_ProcessMapCommand_addr = 0x006D1428;

using BsHandCursor_Hide_t = void (*)(void *cursor);
inline constexpr std::uintptr_t BsHandCursor_Hide_addr = 0x001FA86C;

using Room_GetCurrentId_t = int (*)();
inline constexpr std::uintptr_t Room_GetCurrentId_addr = 0x002F75CC;

using BsMenuTab_WaitUpdate_t = void (*)(void *tab);
inline constexpr std::uintptr_t BsMenuTab_WaitUpdate_addr = 0x006D4444;

using BsMenuTab_MenuOutEnter_t = void (*)(void *tab);
inline constexpr std::uintptr_t BsMenuTab_MenuOutEnter_addr = 0x006D4EE8;

using BsMenuTab_MenuOutWaitUpdate_t = void (*)(void *tab);
inline constexpr std::uintptr_t BsMenuTab_MenuOutWaitUpdate_addr = 0x006D67F0;

using BsMenuTab_ChangeState_t = void (*)(void *state_machine, unsigned int calc_function, int calc_adjustor);
inline constexpr std::uintptr_t BsMenuTab_ChangeState_addr = 0x0081B41C;

using BsMenuBg_StartLeave_t = void (*)(void *background, int next_kind);
inline constexpr std::uintptr_t BsMenuBg_StartLeave_addr = 0x00693EE8;

// プロトタイプ未設定
inline constexpr std::uintptr_t BsMenuTab_MapSyncTabsInUpdate_addr = 0x006D6F60;

using TextInput_PublishResult_t = void (*)(unsigned int ready, enum AcnlKeyboardResultF007 result);
inline constexpr std::uintptr_t TextInput_PublishResult_addr = 0x00522D40;

// プロトタイプ未設定
inline constexpr std::uintptr_t vc_PLACEBUILDING_addr = 0x002424F4;

// プロトタイプ未設定
inline constexpr std::uintptr_t Field_RebuildAttributes_addr = 0x00242878;

// プロトタイプ未設定
inline constexpr std::uintptr_t Building_RebuildOccupancy_addr = 0x0024220C;

// プロトタイプ未設定
inline constexpr std::uintptr_t Building_GetName_addr = 0x005C8B44;

// プロトタイプ未設定
inline constexpr std::uintptr_t Building_GetProfile_addr = 0x005C8CB0;

// プロトタイプ未設定
inline constexpr std::uintptr_t Building_GetVillageFilter_addr = 0x005C97A0;

// プロトタイプ未設定
inline constexpr std::uintptr_t Building_IsBridge_addr = 0x006CBDB4;

// プロトタイプ未設定
inline constexpr std::uintptr_t Actor_SpawnByProfile_addr = 0x0057ADFC;

using Actor_RequestDestroy_t = void * (*)(void *actor);
inline constexpr std::uintptr_t Actor_RequestDestroy_addr = 0x005200B8;

// プロトタイプ未設定
inline constexpr std::uintptr_t vc_RELOADFUNC_addr = 0x005B4F98;

// プロトタイプ未設定
inline constexpr std::uintptr_t MapBase_PlaceBuildingIcons_addr = 0x00221190;

// プロトタイプ未設定
inline constexpr std::uintptr_t LytPaneHolder_SetVisible_addr = 0x006A81C4;

// プロトタイプ未設定
inline constexpr std::uintptr_t MapIcon_Update_addr = 0x0060D760;

// プロトタイプ未設定
inline constexpr std::uintptr_t Field_GetAttrAt_addr = 0x006C4F08;

// プロトタイプ未設定
inline constexpr std::uintptr_t FieldAttr_WaterKind_addr = 0x005CD544;

// プロトタイプ未設定
inline constexpr std::uintptr_t Field_TileToWorld_addr = 0x006A6364;

// プロトタイプ未設定
inline constexpr std::uintptr_t gfx_MaterialActivator_Activate_addr = 0x0049C08C;

// プロトタイプ未設定
inline constexpr std::uintptr_t nwgfx_SimpleMaterialActivator_Activate_addr = 0x004A17B8;

using Building_GetFootprint_t = const std::uint8_t * (*)(unsigned int x, unsigned int y, unsigned int building_id);
inline constexpr std::uintptr_t Building_GetFootprint_addr = 0x001B1720;

using MenuFlow_IsCurrentKind_t = bool (*)(unsigned int kind, bool require_running);
inline constexpr std::uintptr_t MenuFlow_IsCurrentKind_addr = 0x00316E7C;

using MenuFlow_SignalKind7Complete_t = bool (*)();
inline constexpr std::uintptr_t MenuFlow_SignalKind7Complete_addr = 0x0052B678;

using MenuFlow_SignalKind13Complete_t = bool (*)();
inline constexpr std::uintptr_t MenuFlow_SignalKind13Complete_addr = 0x0052B644;

using nwlyt_ArcResourceAccessor_RegisterFont_t = void * (*)(void *accessor, const char *name, NwFontResFont *font);
inline constexpr std::uintptr_t nwlyt_ArcResourceAccessor_RegisterFont_addr = 0x004B3FD4;

using nwlyt_ArcResourceAccessor_GetTexture_t = void (*)(void *texture_info_out, void *accessor, const char *name);
inline constexpr std::uintptr_t nwlyt_ArcResourceAccessor_GetTexture_addr = 0x004B5844;

using nwlyt_ArcResourceAccessor_Attach_t = bool (*)(void *accessor, void *arc_data, const char *root_name);
inline constexpr std::uintptr_t nwlyt_ArcResourceAccessor_Attach_addr = 0x004B5900;

using Font_GetNameString_t = const void * (*)(void *manager, int slot);
inline constexpr std::uintptr_t Font_GetNameString_addr = 0x00747528;

using Font_GetLoadedFont_t = NwFontResFont * (*)(void *manager, int slot);
inline constexpr std::uintptr_t Font_GetLoadedFont_addr = 0x0052D6A8;

using SsysMaLayoutNode_FindPane_t = NwLytPane * (*)(SsysMaLayoutNode *node, const char *name);
inline constexpr std::uintptr_t SsysMaLayoutNode_FindPane_addr = 0x00567BAC;

using SsysMaLayoutNode_FindTextBox_t = NwLytTextBox * (*)(SsysMaLayoutNode *node, const char *name);
inline constexpr std::uintptr_t SsysMaLayoutNode_FindTextBox_addr = 0x00567EA0;

using SsysMaLayoutNode_FindBounding_t = void * (*)(SsysMaLayoutNode *node, const char *name);
inline constexpr std::uintptr_t SsysMaLayoutNode_FindBounding_addr = 0x00567EFC;

using SsysMaLayoutNode_FindGroup_t = void * (*)(SsysMaLayoutNode *node, const char *name);
inline constexpr std::uintptr_t SsysMaLayoutNode_FindGroup_addr = 0x004B4328;

using nwlyt_Layout_Build_t = bool (*)(void *nw_layout, const void *clyt_data, void *resource_accessor);
inline constexpr std::uintptr_t nwlyt_Layout_Build_addr = 0x004B9474;

using script_WordFix38_Ctor_t = ScriptWordFix38 * (*)(ScriptWordFix38 *word);
inline constexpr std::uintptr_t script_WordFix38_Ctor_addr = 0x0056CE48;

using PWorkList_BuildEntries_t = bool (*)(void *list);
inline constexpr std::uintptr_t PWorkList_BuildEntries_addr = 0x006EDEE0;

using GpuCache_QueueFlushRange_t = void (*)(const void *address, unsigned int bytes);
inline constexpr std::uintptr_t GpuCache_QueueFlushRange_addr = 0x0012D294;

using nwfont_TextWriter_Dtor_t = void (*)(NwFontTextWriter *writer);
inline constexpr std::uintptr_t nwfont_TextWriter_Dtor_addr = 0x004D5BCC;

using ArcResAccReader_Ctor_t = ArcResAccReader * (*)(ArcResAccReader *reader);
inline constexpr std::uintptr_t ArcResAccReader_Ctor_addr = 0x00120D54;

using ArcResAccReader_LoadArcStep_t = bool (*)(ArcResAccReader *reader, const char *path);
inline constexpr std::uintptr_t ArcResAccReader_LoadArcStep_addr = 0x00567244;

using ArcResAccReader_Dtor_t = ArcResAccReader * (*)(ArcResAccReader *reader);
inline constexpr std::uintptr_t ArcResAccReader_Dtor_addr = 0x00567310;

using ArcResAccReader_RegisterTextures_t = bool (*)(ArcResAccReader *reader);
inline constexpr std::uintptr_t ArcResAccReader_RegisterTextures_addr = 0x00568CFC;

using ssys_ma_lyt_Layout_Ctor_t = SsysMaLayoutNode * (*)(SsysMaLayoutNode *layout);
inline constexpr std::uintptr_t ssys_ma_lyt_Layout_Ctor_addr = 0x0012653C;

using ssys_ma_lyt_Layout_Dtor_t = SsysMaLayoutNode * (*)(SsysMaLayoutNode *layout);
inline constexpr std::uintptr_t ssys_ma_lyt_Layout_Dtor_addr = 0x005BEB4C;

using ssys_ma_lyt_Layout_Build_t = bool (*)(SsysMaLayoutNode *layout, const char *name, void *resource_holder, unsigned int command_bytes);
inline constexpr std::uintptr_t ssys_ma_lyt_Layout_Build_addr = 0x005685A4;

using ssys_ma_lyt_Layout_UnbindAllAnimations_t = void (*)(SsysMaLayoutNode *layout);
inline constexpr std::uintptr_t ssys_ma_lyt_Layout_UnbindAllAnimations_addr = 0x00133A5C;

using UiAnim_SetFrame_t = void (*)(UiAnim *anim, float frame);
inline constexpr std::uintptr_t UiAnim_SetFrame_addr = 0x00568C00;

using Pane_GetAnchorOffset_t = AcnlUiPoint2 (*)(const NwLytPane *pane);
inline constexpr std::uintptr_t Pane_GetAnchorOffset_addr = 0x0073B5C4;

using nwfont_TextWriter_CalcStringWidth_t = float (*)(const NwFontTextWriter *writer, const std::uint16_t *text, int length);
inline constexpr std::uintptr_t nwfont_TextWriter_CalcStringWidth_addr = 0x008268E0;

using nwfont_CharWriter_RecomputeScale_t = void (*)(NwFontTextWriter *writer, float width, float height);
inline constexpr std::uintptr_t nwfont_CharWriter_RecomputeScale_addr = 0x004D51B0;

using UiAnim_Ctor_t = UiAnim * (*)(UiAnim *anim);
inline constexpr std::uintptr_t UiAnim_Ctor_addr = 0x001261EC;

using UiAnim_Dtor_t = UiAnim * (*)(UiAnim *anim);
inline constexpr std::uintptr_t UiAnim_Dtor_addr = 0x00568CAC;

using UiAnim_Load_t = bool (*)(UiAnim *anim, const char *name, ArcResAccReader *reader);
inline constexpr std::uintptr_t UiAnim_Load_addr = 0x00568A04;

using UiAnim_Init_t = int (*)(struct UiAnim *anim, void *res);
inline constexpr std::uintptr_t UiAnim_Init_addr = 0x00568B94;

using UiAnim_Step_t = int (*)(struct UiAnim *anim);
inline constexpr std::uintptr_t UiAnim_Step_addr = 0x00568964;

using UiAnim_IsFinished_t = bool (*)(const UiAnim *anim);
inline constexpr std::uintptr_t UiAnim_IsFinished_addr = 0x0074F58C;

using Layout_BindAnim_t = void (*)(SsysMaLayoutNode *layout, UiAnim *anim);
inline constexpr std::uintptr_t Layout_BindAnim_addr = 0x004B8ECC;

using Layout_UnbindAnim_t = void (*)(SsysMaLayoutNode *layout, UiAnim *anim);
inline constexpr std::uintptr_t Layout_UnbindAnim_addr = 0x00568840;

using nw_lyt_Layout_AnimatePanes_t = void (*)(void *layoutImpl, unsigned int flags);
inline constexpr std::uintptr_t nw_lyt_Layout_AnimatePanes_addr = 0x004B9718;

using nwlyt_TextBox_SetString_t = std::uint16_t (*)(NwLytTextBox *text_box, const std::uint16_t *text, unsigned int destination, unsigned int length);
inline constexpr std::uintptr_t nwlyt_TextBox_SetString_addr = 0x004BACBC;

using nwlyt_TextBox_AllocStringBuffer_0_t = void (*)(NwLytTextBox *text_box, unsigned int capacity, unsigned int flags);
inline constexpr std::uintptr_t nwlyt_TextBox_AllocStringBuffer_0_addr = 0x0013B9A8;

using SelectBase_SetupStep_t = bool (*)(void *list, ArcResAccReader *reader, void *heap);
inline constexpr std::uintptr_t SelectBase_SetupStep_addr = 0x001C513C;

using SelectBase_StartEnter_t = void (*)(void *list);
inline constexpr std::uintptr_t SelectBase_StartEnter_addr = 0x001C58F4;

using SelectBase_StartLeave_t = void (*)(void *list);
inline constexpr std::uintptr_t SelectBase_StartLeave_addr = 0x001C5A34;

using SelectBase_WaitCalc_t = void (*)(void *list);
inline constexpr std::uintptr_t SelectBase_WaitCalc_addr = 0x001B0698;

using SelectBase_Update_t = void (*)(void *self);
inline constexpr std::uintptr_t SelectBase_Update_addr = 0x001B0314;

using SelectBase_Draw_t = void (*)(void *self);
inline constexpr std::uintptr_t SelectBase_Draw_addr = 0x001C58D0;

using SelectBase_Finalize_t = void (*)(void *self);
inline constexpr std::uintptr_t SelectBase_Finalize_addr = 0x001B0288;

using vc_ACSYSTEM_DATA1_t = void (*)(SsysMaLayoutNode *unused_layout, UiAnim *anim, void *group, bool recursive);
inline constexpr std::uintptr_t vc_ACSYSTEM_DATA1_addr = 0x00567A50;

using vc_DATA3_t = void (*)(SsysMaLayoutNode *unused_layout, UiAnim *anim, void *group, bool recursive);
inline constexpr std::uintptr_t vc_DATA3_addr = 0x00567DA4;

using nwlyt_TextBox_ConfigureTextWriter_t = void (*)(void *textbox, void *text_writer);
inline constexpr std::uintptr_t nwlyt_TextBox_ConfigureTextWriter_addr = 0x004BAD78;

using CommonScrollBar_ApplyDragPoint_t = void (*)(void *scroll, const float *point);
inline constexpr std::uintptr_t CommonScrollBar_ApplyDragPoint_addr = 0x00299F7C;

using InstSelect8_Ctor_t = InstSelect8 * (*)(InstSelect8 *list);
inline constexpr std::uintptr_t InstSelect8_Ctor_addr = 0x007C6EB0;

using InstSelect_SetSelectVisual_t = void (*)(void *list, int selected, int previous);
inline constexpr std::uintptr_t InstSelect_SetSelectVisual_addr = 0x001AF858;

using ButtonActionControl_GetDecidedIndex_t = int (*)(void *self);
inline constexpr std::uintptr_t ButtonActionControl_GetDecidedIndex_addr = 0x0072294C;

using ButtonActionControl_IsDecided_t = bool (*)(const void *control);
inline constexpr std::uintptr_t ButtonActionControl_IsDecided_addr = 0x00722C34;

using ButtonActionControl_ClearDecided_t = void (*)(void *control);
inline constexpr std::uintptr_t ButtonActionControl_ClearDecided_addr = 0x002F72C4;

using ButtonActionControl_Decide_t = void (*)(void *control);
inline constexpr std::uintptr_t ButtonActionControl_Decide_addr = 0x002F6C28;

using Heap_Alloc_t = void * (*)(unsigned int size, void *heap, int alignment);
inline constexpr std::uintptr_t Heap_Alloc_addr = 0x002FD0CC;

using Game_PlaySound_t = void (*)(AcnlCatalogSoundId_F015 soundId);
inline constexpr std::uintptr_t Game_PlaySound_addr = 0x0058C7D4;

using sead_ExpHeap_getFreeSize_t = unsigned int (*)(SeadExpHeapPrefix *heap);
inline constexpr std::uintptr_t sead_ExpHeap_getFreeSize_addr = 0x0074D744;

using sead_ExpHeap_getMaxAllocatableSize_t = unsigned int (*)(SeadExpHeapPrefix *heap, int alignment);
inline constexpr std::uintptr_t sead_ExpHeap_getMaxAllocatableSize_addr = 0x0074D8B0;

using graphic_MemoryMgr_FreeByMemoryType_t = void (*)(void *manager, unsigned int memory_type, unsigned int kind, unsigned int unused, void *pointer);
inline constexpr std::uintptr_t graphic_MemoryMgr_FreeByMemoryType_addr = 0x00616510;

using nwfont_TextWriter_Ctor_t = NwFontTextWriter * (*)(NwFontTextWriter *writer);
inline constexpr std::uintptr_t nwfont_TextWriter_Ctor_addr = 0x007E8488;

using CommonScrollBar_UpdateDrag_t = void (*)(CommonScrollBar *scroll_bar);
inline constexpr std::uintptr_t CommonScrollBar_UpdateDrag_addr = 0x00298664;

using CommonScrollBar_AttachTo_t = void (*)(CommonScrollBar *scroll_bar, NwLytPane *parent);
inline constexpr std::uintptr_t CommonScrollBar_AttachTo_addr = 0x00298018;

using CommonScrollBar_SetPos_t = void (*)(CommonScrollBar *scroll_bar, int top);
inline constexpr std::uintptr_t CommonScrollBar_SetPos_addr = 0x002987A8;

using Touch_IsDragHoldReady_t = bool (*)(const void *touch);
inline constexpr std::uintptr_t Touch_IsDragHoldReady_addr = 0x001B7A18;

using GameInput_GetTouchPixelPosition_t = const AcnlUiPoint2 * (*)();
inline constexpr std::uintptr_t GameInput_GetTouchPixelPosition_addr = 0x00520DEC;

using Layout_TransformTouchPixelsToLocal_t = void (*)(void *layout, const AcnlUiPoint2 *pixels, AcnlUiPoint2 *local);
inline constexpr std::uintptr_t Layout_TransformTouchPixelsToLocal_addr = 0x0074F3FC;

using vc_NPC_2_SETUP_t = bool (*)(void *message_data, void *word, const char *label, unsigned int index);
inline constexpr std::uintptr_t vc_NPC_2_SETUP_addr = 0x0075B8A8;

// プロトタイプ未設定
inline constexpr std::uintptr_t Field_DeleteItemAt_addr = 0x006FA828;

using Item_GetCategory_t = unsigned int (*)(std::uint16_t *item);
inline constexpr std::uintptr_t Item_GetCategory_addr = 0x002FCCD4;

using Item_IsFlowerCategory_t = bool (*)(int category);
inline constexpr std::uintptr_t Item_IsFlowerCategory_addr = 0x002FCE5C;

using Item_IsBuriedFlag_t = int (*)(int arg1);
inline constexpr std::uintptr_t Item_IsBuriedFlag_addr = 0x002FCBA0;

using Item_IsMyDesign_t = BOOL (*)(std::uint16_t *item);
inline constexpr std::uintptr_t Item_IsMyDesign_addr = 0x007683E4;

using ItemSelectNameWindow_Ctor_t = ItemSelectNameWindow * (*)(ItemSelectNameWindow *self);
inline constexpr std::uintptr_t ItemSelectNameWindow_Ctor_addr = 0x0031E2B0;

using ItemSelectNameWindow_Dtor_t = void * (*)(ItemSelectNameWindow *self);
inline constexpr std::uintptr_t ItemSelectNameWindow_Dtor_addr = 0x0031E384;

using ItemSelectNameWindow_LoadArcStep_t = BOOL (*)(ItemSelectNameWindow *self);
inline constexpr std::uintptr_t ItemSelectNameWindow_LoadArcStep_addr = 0x0031E26C;

using ItemSelectNameWindow_Build_t = void (*)(ItemSelectNameWindow *self, void *holder);
inline constexpr std::uintptr_t ItemSelectNameWindow_Build_addr = 0x0031DECC;

using ItemSelectNameWindow_Show_t = void (*)(ItemSelectNameWindow *self, int arg2, int arg3, std::uint32_t *arg4);
inline constexpr std::uintptr_t ItemSelectNameWindow_Show_addr = 0x0031DB88;

using ItemSelectNameWindow_Hide_t = int (*)(ItemSelectNameWindow *self);
inline constexpr std::uintptr_t ItemSelectNameWindow_Hide_addr = 0x0031DB64;

using ItemSelectNameWindow_UpdatePosition_t = void (*)(ItemSelectNameWindow *self);
inline constexpr std::uintptr_t ItemSelectNameWindow_UpdatePosition_addr = 0x0031D908;

using ItemName_MakeWordFix_t = void * (*)(void *buf, int item, void *design_owner);
inline constexpr std::uintptr_t ItemName_MakeWordFix_addr = 0x002FE9FC;

using BsMenuMapList_Ctor_t = BsMenuMapList * (*)(BsMenuMapList *self);
inline constexpr std::uintptr_t BsMenuMapList_Ctor_addr = 0x0022500C;

using BsMenuMapList_SetupLayout_t = int (*)(BsMenuMapList *self, int arg2, int arg3, char arg4);
inline constexpr std::uintptr_t BsMenuMapList_SetupLayout_addr = 0x002247B4;

using BsMenuMapList_SetupRows_t = int (*)(BsMenuMapList *self);
inline constexpr std::uintptr_t BsMenuMapList_SetupRows_addr = 0x002245AC;

using BsMenuMapList_SetupButtons_t = int (*)(BsMenuMapList *self);
inline constexpr std::uintptr_t BsMenuMapList_SetupButtons_addr = 0x00223D7C;

using BsMenuMapList_AddEntry_t = void (*)(BsMenuMapList *self, int unused, int entry_id, char entry_kind, char icon_index);
inline constexpr std::uintptr_t BsMenuMapList_AddEntry_addr = 0x00224700;

using BsMenuMapList_UpdatePageButtons_t = void (*)(BsMenuMapList *self);
inline constexpr std::uintptr_t BsMenuMapList_UpdatePageButtons_addr = 0x00224334;

using BsMenuMapList_OpenFixed_t = void (*)(BsMenuMapList *self);
inline constexpr std::uintptr_t BsMenuMapList_OpenFixed_addr = 0x00224E4C;

using BsMenuMapList_SelectById_t = int (*)(BsMenuMapList *self, int arg2, int arg3);
inline constexpr std::uintptr_t BsMenuMapList_SelectById_addr = 0x0022392C;

using BsMenuMapList_SetSelected_t = int (*)(BsMenuMapList *self, int arg2, int arg3);
inline constexpr std::uintptr_t BsMenuMapList_SetSelected_addr = 0x002241E8;

using BsMenuMapList_SetRow_t = int (*)(BsMenuMapList *self, int arg2, int arg3, int arg4, int arg5);
inline constexpr std::uintptr_t BsMenuMapList_SetRow_addr = 0x00224B88;

using BsMenuMapList_BindAnim_t = void (*)(BsMenuMapList *self, int anim_index, float frame);
inline constexpr std::uintptr_t BsMenuMapList_BindAnim_addr = 0x00224F18;

using BsMenuMapList_UnbindAnim_t = void (*)(BsMenuMapList *self, int arg2);
inline constexpr std::uintptr_t BsMenuMapList_UnbindAnim_addr = 0x00223C74;

using BsMenuMapList_Release_t = void (*)(BsMenuMapList *self);
inline constexpr std::uintptr_t BsMenuMapList_Release_addr = 0x00224DE8;

using BsMenuMapList_Dtor_t = int (*)(BsMenuMapList *self);
inline constexpr std::uintptr_t BsMenuMapList_Dtor_addr = 0x00225210;

using ButtonActionControl_StateWait_t = void (*)(void *self);
inline constexpr std::uintptr_t ButtonActionControl_StateWait_addr = 0x002F6810;

using ButtonActionControl_Update_t = void (*)(void *self);
inline constexpr std::uintptr_t ButtonActionControl_Update_addr = 0x002F7744;

using ButtonActionNode_PlayDecideSound_t = void (*)(ButtonActionNode *self);
inline constexpr std::uintptr_t ButtonActionNode_PlayDecideSound_addr = 0x0071C338;

using nwlyt_Pane_InsertChild_t = void (*)(int arg1, int arg2, int arg3);
inline constexpr std::uintptr_t nwlyt_Pane_InsertChild_addr = 0x004B6100;

using nwlyt_Pane_RemoveChild_t = void (*)(int arg1, int arg2);
inline constexpr std::uintptr_t nwlyt_Pane_RemoveChild_addr = 0x004B6130;

using nwlyt_Pane_AppendChild_t = void (*)(int arg1, int arg2);
inline constexpr std::uintptr_t nwlyt_Pane_AppendChild_addr = 0x004B60DC;

using vc_ACSYSTEM_DATA2_t = void (*)(SsysMaLayoutNode *layout);
inline constexpr std::uintptr_t vc_ACSYSTEM_DATA2_addr = 0x00568030;

using Game_PlaySePanRepeatVaried_t = void (*)(int sound_id, float pan);
inline constexpr std::uintptr_t Game_PlaySePanRepeatVaried_addr = 0x005827D0;

using fgobj_Object_DrawCached_t = int (*)(FgobjObject *self, int arg2, int arg3);
inline constexpr std::uintptr_t fgobj_Object_DrawCached_addr = 0x0058F6B8;

using fgobj_Object_DrawFull_t = unsigned int * (*)(int arg1, int arg2, float *arg3);
inline constexpr std::uintptr_t fgobj_Object_DrawFull_addr = 0x0058FA78;

using gfx_RenderContext_BindMaterial_t = void (*)(int arg1, int arg2);
inline constexpr std::uintptr_t gfx_RenderContext_BindMaterial_addr = 0x00494B4C;

using gfx_BindShape_t = void (*)(void *ctx, void *mesh);
inline constexpr std::uintptr_t gfx_BindShape_addr = 0x004957C4;

using gfx_DrawShapePrimitives_t = void (*)(int arg1, int *arg2, int *arg3, int arg4);
inline constexpr std::uintptr_t gfx_DrawShapePrimitives_addr = 0x0048D51C;

using TevStage_Init_t = void (*)(std::uint8_t *arg1, int arg2);
inline constexpr std::uintptr_t TevStage_Init_addr = 0x0034A178;

using TevStage_Emit_t = int * (*)(std::uint8_t *arg1, int *arg2);
inline constexpr std::uintptr_t TevStage_Emit_addr = 0x0072721C;

using GpuCmd_Advance_t = void * (*)(unsigned int bytes);
inline constexpr std::uintptr_t GpuCmd_Advance_addr = 0x001280B4;

using gfx_ResetDrawStateCache_t = int (*)(int arg);
inline constexpr std::uintptr_t gfx_ResetDrawStateCache_addr = 0x004EF898;

using ItemSelectWindow_Ctor_t = ItemSelectWindow * (*)(ItemSelectWindow *self);
inline constexpr std::uintptr_t ItemSelectWindow_Ctor_addr = 0x002BAFC0;

using ItemSelectWindow_Dtor_t = std::uint8_t * (*)(ItemSelectWindow *self);
inline constexpr std::uintptr_t ItemSelectWindow_Dtor_addr = 0x002BB13C;

using ItemSelectWindow_LoadArcStep_t = BOOL (*)(ItemSelectWindow *self);
inline constexpr std::uintptr_t ItemSelectWindow_LoadArcStep_addr = 0x002BAC48;

using ItemSelectWindow_Build_t = int (*)(ItemSelectWindow *self, int arg2);
inline constexpr std::uintptr_t ItemSelectWindow_Build_addr = 0x002BA8B0;

using ItemSelectWindow_Open_t = std::uint32_t * (*)(ItemSelectWindow *self, int arg2);
inline constexpr std::uintptr_t ItemSelectWindow_Open_addr = 0x002BAF48;

using ItemSelectWindow_ChangeState_t = void (*)(ItemSelectWindow *self, unsigned int calc_function, int calc_adjustor);
inline constexpr std::uintptr_t ItemSelectWindow_ChangeState_addr = 0x00818528;

using ItemSelectWindow_Update_t = void (*)(ItemSelectWindow *self);
inline constexpr std::uintptr_t ItemSelectWindow_Update_addr = 0x002BABAC;

using ItemSelectWindow_SetNameVisible_t = int (*)(ItemSelectWindow *self, char arg2);
inline constexpr std::uintptr_t ItemSelectWindow_SetNameVisible_addr = 0x002B9F64;

using ItemSelectWindow_Idle_Calc_t = void (*)(ItemSelectWindow *self);
inline constexpr std::uintptr_t ItemSelectWindow_Idle_Calc_addr = 0x002B9F5C;

using ItemSelectWindow_Decided_Calc_t = void (*)(ItemSelectWindow *self);
inline constexpr std::uintptr_t ItemSelectWindow_Decided_Calc_addr = 0x002BA29C;

using ItemSelectWindow_SelectOut_Calc_t = void (*)(ItemSelectWindow *self);
inline constexpr std::uintptr_t ItemSelectWindow_SelectOut_Calc_addr = 0x002BA2A0;

using ItemParam_GetRecord_t = const ItemParamRecord * (*)(const ItemID *item);
inline constexpr std::uintptr_t ItemParam_GetRecord_addr = 0x00535188;

using Item_GetFieldObjDef_t = int (*)(std::uint16_t *item);
inline constexpr std::uintptr_t Item_GetFieldObjDef_addr = 0x002FD064;

using ItemModel_NameForType_t = const char * (*)(std::uint8_t *arg1, int arg2);
inline constexpr std::uintptr_t ItemModel_NameForType_addr = 0x005350C0;

using Field_GetCollisionClassAtCellXZ_t = int (*)(int x, int z, int layer);
inline constexpr std::uintptr_t Field_GetCollisionClassAtCellXZ_addr = 0x00300A84;

using FurnitureItem_HasVariantFlags_t = BOOL (*)(const ItemID *item);
inline constexpr std::uintptr_t FurnitureItem_HasVariantFlags_addr = 0x0076BE04;

using FurnitureItem_IsVariantClass8_t = BOOL (*)(const ItemID *item);
inline constexpr std::uintptr_t FurnitureItem_IsVariantClass8_addr = 0x00313654;

using Item_IsInParamRange_t = BOOL (*)(const ItemID *item);
inline constexpr std::uintptr_t Item_IsInParamRange_addr = 0x002FCB40;

using Item_IsWrapped_t = BOOL (*)(const ItemID *item);
inline constexpr std::uintptr_t Item_IsWrapped_addr = 0x00767930;

using ItemMenu_Build_t = int (*)(BsMenuItem *self, unsigned int slot);
inline constexpr std::uintptr_t ItemMenu_Build_addr = 0x0019B7B0;

using ItemSelectSystem_SetOptionCount_t = int (*)(AcnlItemSelectSystemPrefixF010 *self, int count, int cancel_index);
inline constexpr std::uintptr_t ItemSelectSystem_SetOptionCount_addr = 0x005E3D48;

using ItemSelectSystem_SetOptionDescriptor_t = int (*)(AcnlItemSelectSystemPrefixF010 *self, int index, const AcnlItemOptionDescriptorF010 *descriptor);
inline constexpr std::uintptr_t ItemSelectSystem_SetOptionDescriptor_addr = 0x005E3D1C;

using ItemSelectSystem_CommitOptions_t = int (*)(AcnlItemSelectSystemPrefixF010 *self);
inline constexpr std::uintptr_t ItemSelectSystem_CommitOptions_addr = 0x005E3D10;

using ItemSelectSystem_GetSelectedRow_t = AcnlItemSelectRowF010 * (*)(AcnlItemSelectSystemPrefixF010 *self);
inline constexpr std::uintptr_t ItemSelectSystem_GetSelectedRow_addr = 0x007592E0;

using ItemSelectSystem_ClearSelection_t = int (*)(AcnlItemSelectSystemPrefixF010 *self);
inline constexpr std::uintptr_t ItemSelectSystem_ClearSelection_addr = 0x007592D4;

// プロトタイプ未設定
inline constexpr std::uintptr_t ItemSelectWindow_IsIdle_addr = 0x0071C610;

using BsMenuItem_SelectWindowDecide_Calc_t = unsigned int (*)(BsMenuItem *self);
inline constexpr std::uintptr_t BsMenuItem_SelectWindowDecide_Calc_addr = 0x0019ED80;

using BsMenuItem_ChangeState_t = void (*)(void *state_machine, unsigned int calc_function, int calc_adjustor);
inline constexpr std::uintptr_t BsMenuItem_ChangeState_addr = 0x00815E8C;

using BsMenuItem_WaitInput_Calc_t = int (*)(BsMenuItem *self);
inline constexpr std::uintptr_t BsMenuItem_WaitInput_Calc_addr = 0x0019CB74;

using Item_GetParamCategory_t = unsigned int (*)(const ItemID *item);
inline constexpr std::uintptr_t Item_GetParamCategory_addr = 0x002FCB64;

using Item_GetSellPrice_t = int (*)(const ItemID *item);
inline constexpr std::uintptr_t Item_GetSellPrice_addr = 0x00305688;

using BsSkb_ReturnWait_Calc_t = int (*)(void *self);
inline constexpr std::uintptr_t BsSkb_ReturnWait_Calc_addr = 0x0057D720;

using TextManager_SetText_t = int (*)(TextManager *tm, const std::uint16_t *text, int length);
inline constexpr std::uintptr_t TextManager_SetText_addr = 0x00522638;

using TextManager_InputChar_t = int (*)(TextManager *tm, std::uint16_t ch, int romaji_mode, int a4);
inline constexpr std::uintptr_t TextManager_InputChar_addr = 0x005216FC;

using TextManager_Backspace_t = int (*)(TextManager *tm, int a2);
inline constexpr std::uintptr_t TextManager_Backspace_addr = 0x005226EC;

using Date_GetRaw_t = GohanNativeDate * (*)();
inline constexpr std::uintptr_t Date_GetRaw_addr = 0x002FB3A4;

using Time_SetFromDate_t = void (*)(const GohanNativeDate *date);
inline constexpr std::uintptr_t Time_SetFromDate_addr = 0x0056C5BC;

// プロトタイプ未設定
inline constexpr std::uintptr_t Time_StoreToSave_addr = 0x0056A9C4;

using Menu_RequestOpen_t = int (*)(int menuId, char arg);
inline constexpr std::uintptr_t Menu_RequestOpen_addr = 0x006D1330;

using Menu_IsIdleAndEmpty_t = bool (*)();
inline constexpr std::uintptr_t Menu_IsIdleAndEmpty_addr = 0x006D1074;

using NetGame_GetFlag132AD_t = std::uint8_t (*)();
inline constexpr std::uintptr_t NetGame_GetFlag132AD_addr = 0x00300914;

using Room_HasFlags_t = bool (*)(unsigned int mask, int roomId);
inline constexpr std::uintptr_t Room_HasFlags_addr = 0x002F75E4;

using ButtonActionControl_ResetAllButtons_t = void (*)(void *control);
inline constexpr std::uintptr_t ButtonActionControl_ResetAllButtons_addr = 0x002F6E40;

using BsMenuChest_Ctor_t = AcnlBsMenuChestPrefixF006 * (*)(AcnlBsMenuChestPrefixF006 *self);
inline constexpr std::uintptr_t BsMenuChest_Ctor_addr = 0x001C42D4;

// プロトタイプ未設定
inline constexpr std::uintptr_t BsMenuChest_Dtor_addr = 0x001C4408;

// プロトタイプ未設定
inline constexpr std::uintptr_t BsMenuChest_DeletingDtor_addr = 0x001C4380;

using BsMenuChest_LoadStep_t = int (*)(AcnlBsMenuChestPrefixF006 *self, void *allocator);
inline constexpr std::uintptr_t BsMenuChest_LoadStep_addr = 0x001C3BCC;

using BsMenuChest_Calc_t = int (*)(AcnlBsMenuChestPrefixF006 *self);
inline constexpr std::uintptr_t BsMenuChest_Calc_addr = 0x001C3F54;

using BsMenuChest_SetItemAtUiIndex_t = int (*)(AcnlBsMenuChestPrefixF006 *self, unsigned int ui_index, const ItemID *item);
inline constexpr std::uintptr_t BsMenuChest_SetItemAtUiIndex_addr = 0x001C4238;

using BsMenuChest_WaitInput_t = int (*)(AcnlBsMenuChestPrefixF006 *self);
inline constexpr std::uintptr_t BsMenuChest_WaitInput_addr = 0x001C32F4;

using BsMenuChest_WaitPageOrTab_t = void (*)(AcnlBsMenuChestPrefixF006 *self);
inline constexpr std::uintptr_t BsMenuChest_WaitPageOrTab_addr = 0x001C38A0;

using BsMenuChest_WaitLeave_t = int (*)(AcnlBsMenuChestPrefixF006 *self);
inline constexpr std::uintptr_t BsMenuChest_WaitLeave_addr = 0x001C3214;

using ChangeStockItem_Ctor_t = AcnlChangeStockItemPrefixF006 * (*)(AcnlChangeStockItemPrefixF006 *self);
inline constexpr std::uintptr_t ChangeStockItem_Ctor_addr = 0x00297BDC;

using ChangeStockItem_SetupSlots_t = int (*)(AcnlChangeStockItemPrefixF006 *self, unsigned int ui_base, void *slot_binding);
inline constexpr std::uintptr_t ChangeStockItem_SetupSlots_addr = 0x00297980;

using ChangeStockItem_GetItem_t = ItemID * (*)(AcnlChangeStockItemPrefixF006 *self, unsigned int ui_index);
inline constexpr std::uintptr_t ChangeStockItem_GetItem_addr = 0x0071A0B8;

using ChangeStockItem_SetItem_t = void * (*)(AcnlChangeStockItemPrefixF006 *self, unsigned int ui_index, const ItemID *item);
inline constexpr std::uintptr_t ChangeStockItem_SetItem_addr = 0x00297B28;

using ChangeStockItem_FindEmptyUiIndex_t = int (*)(AcnlChangeStockItemPrefixF006 *self);
inline constexpr std::uintptr_t ChangeStockItem_FindEmptyUiIndex_addr = 0x002978E8;

using ChangeStockItem_RefreshItems_t = int (*)(AcnlChangeStockItemPrefixF006 *self);
inline constexpr std::uintptr_t ChangeStockItem_RefreshItems_addr = 0x00297BA0;

using ChangeListBase_HandlePageStep_t = int (*)(AcnlChangeStockItemPrefixF006 *self, unsigned int ui_index);
inline constexpr std::uintptr_t ChangeListBase_HandlePageStep_addr = 0x00267A50;

using ChangeListBase_UpdatePageCounters_t = int (*)(AcnlChangeStockItemPrefixF006 *self);
inline constexpr std::uintptr_t ChangeListBase_UpdatePageCounters_addr = 0x00267660;

using ChangeListBase_WaitInput_t = int (*)(void *self);
inline constexpr std::uintptr_t ChangeListBase_WaitInput_addr = 0x00267878;

using ChangeRentalBase_ExitUpdate_t = int (*)(void *self);
inline constexpr std::uintptr_t ChangeRentalBase_ExitUpdate_addr = 0x002B79C4;

using ItemDragWindow_SetSlotDisabled_t = int (*)(ItemDragWindow *window, int slot, int disabled);
inline constexpr std::uintptr_t ItemDragWindow_SetSlotDisabled_addr = 0x0026F030;

using ItemDragWindow_ExitUpdate_t = int (*)(ItemDragWindow *self);
inline constexpr std::uintptr_t ItemDragWindow_ExitUpdate_addr = 0x0026EC94;

using UiAnim_SetFrameToEnd_t = void (*)(UiAnim *self);
inline constexpr std::uintptr_t UiAnim_SetFrameToEnd_addr = 0x00568928;

using DragIconControl_GetSourceIndex_t = int (*)(struct AcnlDragEndpointsF008 *control);
inline constexpr std::uintptr_t DragIconControl_GetSourceIndex_addr = 0x0071A288;

using DragIconControl_GetTargetIndex_t = int (*)(struct AcnlDragEndpointsF008 *control);
inline constexpr std::uintptr_t DragIconControl_GetTargetIndex_addr = 0x0071A23C;

using Heap_AllocDefault_t = void * (*)(unsigned int size);
inline constexpr std::uintptr_t Heap_AllocDefault_addr = 0x00139FF4;

using ButtonActionControl_StateDecideAnim_t = void (*)(void *self);
inline constexpr std::uintptr_t ButtonActionControl_StateDecideAnim_addr = 0x002F6694;

using BsMenuItem_Update_t = int (*)(BsMenuItem *self);
inline constexpr std::uintptr_t BsMenuItem_Update_addr = 0x0019FC58;

using BsMenuItem_Dispose_t = int (*)(BsMenuItem *self);
inline constexpr std::uintptr_t BsMenuItem_Dispose_addr = 0x0019FF4C;

using BsMenuItem_CloseUpdate_t = void (*)(BsMenuItem *self);
inline constexpr std::uintptr_t BsMenuItem_CloseUpdate_addr = 0x0019AAC0;

using DragIconGroup_Ctor_t = AcnlDragIconGroupF010 * (*)(AcnlDragIconGroupF010 *self);
inline constexpr std::uintptr_t DragIconGroup_Ctor_addr = 0x0022CA38;

using DragIconGroup_Setup_t = void (*)(AcnlDragIconGroupF012 *group, const DragIconGroupSetupParams *params);
inline constexpr std::uintptr_t DragIconGroup_Setup_addr = 0x0022C88C;

using DragIconGroup_AddNode_t = void * (*)(AcnlDragIconGroupF012 *group, AcnlPartsDragNodeF012 *node, void *drop_hit_pane);
inline constexpr std::uintptr_t DragIconGroup_AddNode_addr = 0x0022C988;

using PartsDragIconNode_Ctor_t = AcnlPartsDragNodeF010 * (*)(AcnlPartsDragNodeF010 *self);
inline constexpr std::uintptr_t PartsDragIconNode_Ctor_addr = 0x002D0660;

using ButtonActionNode_SetPanes_t = void * (*)(void *self, const AcnlButtonNodeSetupF011 *setup);
inline constexpr std::uintptr_t ButtonActionNode_SetPanes_addr = 0x002B6EC0;

using DragIconControl_AppendIconGroup_t = void * (*)(AcnlDragControlPrefixF010 *control, AcnlDragIconGroupF010 *group);
inline constexpr std::uintptr_t DragIconControl_AppendIconGroup_addr = 0x0029BC24;

using DragIconControl_FinishDrag_t = void (*)(AcnlDragControlPrefixF010 *self, int target_is_not_ground, AcnlCatalogSoundId_F015 sound);
inline constexpr std::uintptr_t DragIconControl_FinishDrag_addr = 0x0029B364;

using SeadList_Remove_t = void * (*)(AcnlMenuScreenListF006 *list, AcnlMenuScreenNodeF006 *node);
inline constexpr std::uintptr_t SeadList_Remove_addr = 0x0013F718;

using SeadList_PushBack_t = void * (*)(AcnlMenuScreenListF006 *list, AcnlMenuScreenNodeF006 *node);
inline constexpr std::uintptr_t SeadList_PushBack_addr = 0x0013F84C;

using nwlyt_Pane_GetLocalRect_t = AcnlUiRectF005 * (*)(AcnlUiRectF005 *rect, const void *pane);
inline constexpr std::uintptr_t nwlyt_Pane_GetLocalRect_addr = 0x0073B43C;

using Mtx34_TransformPoint_t = AcnlUiPoint3F005 * (*)(AcnlUiPoint3F005 *out, const AcnlUiMtx34F005 *matrix, const AcnlUiPoint3F005 *point);
inline constexpr std::uintptr_t Mtx34_TransformPoint_addr = 0x00148CB0;

using CameraGame_ControlRoomSteps_t = unsigned int (*)(AcnlRoomCameraPrefix *camera);
inline constexpr std::uintptr_t CameraGame_ControlRoomSteps_addr = 0x001A386C;

using CameraGame_ApplyTarget_t = float (*)(AcnlRoomCameraPrefix *camera);
inline constexpr std::uintptr_t CameraGame_ApplyTarget_addr = 0x001A5124;

using CameraGame_ApplyProfile_t = void (*)(AcnlRoomCameraPrefix *camera, const RoomCameraProfile20 *profile);
inline constexpr std::uintptr_t CameraGame_ApplyProfile_addr = 0x001A3160;

using CameraGame_CopyProfileWithYaw_t = void (*)(AcnlRoomCameraPrefix *camera, RoomCameraProfile20 *out, int profileId, const std::uint16_t *yawOverride);
inline constexpr std::uintptr_t CameraGame_CopyProfileWithYaw_addr = 0x001A4DB8;

using CameraInterpolation_GetRecord_t = const RoomCameraInterpolation16 * (*)(int index);
inline constexpr std::uintptr_t CameraInterpolation_GetRecord_addr = 0x006E158C;

using AngleU16_Sin_t = float (*)(unsigned int angle);
inline constexpr std::uintptr_t AngleU16_Sin_addr = 0x0047D2C4;

using AngleU16_Cos_t = float (*)(unsigned int angle);
inline constexpr std::uintptr_t AngleU16_Cos_addr = 0x0047D28C;

using applet_ErrEulaMgr_IsInputBlocked_t = bool (*)();
inline constexpr std::uintptr_t applet_ErrEulaMgr_IsInputBlocked_addr = 0x005CDAE4;

using FtrActorRef_GetOrInvalidate_t = AcnlFurnitureLifecyclePrefix_F016 * (*)(int *index);
inline constexpr std::uintptr_t FtrActorRef_GetOrInvalidate_addr = 0x004E8650;

using AcFtr_ChangeState_t = int (*)(AcnlFurnitureLifecyclePrefix_F016 *actor, AcnlFurnitureState_F016 state);
inline constexpr std::uintptr_t AcFtr_ChangeState_addr = 0x0056FD10;

using Room_TryPutFurnitureAt_t = int (*)(AcnlFurniturePlacementRecord_F016 *out, int x, int z, unsigned int rotation, const ItemID *item, int layer, int player_x, int player_z, int player_quadrant, int search_pattern);
inline constexpr std::uintptr_t Room_TryPutFurnitureAt_addr = 0x006920CC;

using BsFtrMgr_SpawnFromRecord_t = void * (*)(const AcnlFurniturePlacementRecord_F016 *record);
inline constexpr std::uintptr_t BsFtrMgr_SpawnFromRecord_addr = 0x0068FA84;

using Field_WorldToCellXZ_t = void (*)(int *out_x, int *out_z, const float *world_pos);
inline constexpr std::uintptr_t Field_WorldToCellXZ_addr = 0x00317090;

using Room_GetInteriorCellBounds_t = int (*)(int *minX, int *minZ, int *maxX, int *maxZ);
inline constexpr std::uintptr_t Room_GetInteriorCellBounds_addr = 0x002853A8;

using FtrObjectTable_GetCurrent_t = AcnlFurnitureLifecyclePrefix_F016 ** (*)();
inline constexpr std::uintptr_t FtrObjectTable_GetCurrent_addr = 0x004E9314;

using FtrObjectTable_CountFreeSlots_t = int (*)(AcnlFurnitureLifecyclePrefix_F016 **table);
inline constexpr std::uintptr_t FtrObjectTable_CountFreeSlots_addr = 0x007449D4;

using AcFtr_BuildAnchorWorldMatrix_t = void (*)(const AcnlFurnitureLifecyclePrefix_F016 *actor, float *out_mtx34, const float *offset_xyz, const std::uint16_t *yaw_delta, int apply_draw_offset);
inline constexpr std::uintptr_t AcFtr_BuildAnchorWorldMatrix_addr = 0x00751220;

using HouseRoom_SetWallpaper_t = int (*)(const ItemID *item, int play_sound);
inline constexpr std::uintptr_t HouseRoom_SetWallpaper_addr = 0x002C5FA8;

using HouseRoom_SetFlooring_t = int (*)(const ItemID *item, int play_sound);
inline constexpr std::uintptr_t HouseRoom_SetFlooring_addr = 0x002C6CCC;

using RoomData_SetWallpaper_t = ItemID * (*)(void *room_data, const ItemID *item);
inline constexpr std::uintptr_t RoomData_SetWallpaper_addr = 0x002D52D4;

using RoomData_SetFlooring_t = ItemID * (*)(void *room_data, const ItemID *item);
inline constexpr std::uintptr_t RoomData_SetFlooring_addr = 0x002D5728;

using Room_GetHouseOwnerPlayerIndex_t = int (*)(int room_id);
inline constexpr std::uintptr_t Room_GetHouseOwnerPlayerIndex_addr = 0x006F9728;

using Room_GetSaveRoomData_t = void * (*)(int room_id);
inline constexpr std::uintptr_t Room_GetSaveRoomData_addr = 0x006F8F24;

using Room_IsCurrentPlayerOwnerOfRoom2000_t = int (*)(int roomId);
inline constexpr std::uintptr_t Room_IsCurrentPlayerOwnerOfRoom2000_addr = 0x005B3438;

using vc_PLAYER_2_PPOFFSET_t = unsigned int (*)(unsigned int online_slot);
inline constexpr std::uintptr_t vc_PLAYER_2_PPOFFSET_addr = 0x002FF92C;

using ModelInstance_GetModelNode_t = unsigned int (*)(const T022_ModelHolderPrefix *holder);
inline constexpr std::uintptr_t ModelInstance_GetModelNode_addr = 0x004F05F4;

using ResModel_FindMaterialByName_t = unsigned int (*)(const unsigned int *resource, const char *name);
inline constexpr std::uintptr_t ResModel_FindMaterialByName_addr = 0x004A90FC;

using nwlyt_DrawPaneTreeToCurrentList_t = unsigned int * (*)(NwLytDrawContext *draw_context, void *layout, NwLytDrawInfo *draw_info);
inline constexpr std::uintptr_t nwlyt_DrawPaneTreeToCurrentList_addr = 0x004D7174;

using FurnitureFootprint_Init_t = AcnlFurnitureFootprint_F016 * (*)(AcnlFurnitureFootprint_F016 *footprint, const ItemID *item, unsigned int rotation);
inline constexpr std::uintptr_t FurnitureFootprint_Init_addr = 0x004E8880;

using FurnitureFootprint_GetCellCount_t = unsigned int (*)(const AcnlFurnitureFootprint_F016 *footprint);
inline constexpr std::uintptr_t FurnitureFootprint_GetCellCount_addr = 0x00744BDC;

using FurnitureFootprint_GetCellOffset_t = const int * (*)(const AcnlFurnitureFootprint_F016 *footprint, unsigned int index);
inline constexpr std::uintptr_t FurnitureFootprint_GetCellOffset_addr = 0x00744BFC;

using ItemParam_HasFurnitureActorFamily_t = int (*)(const ItemParamRecord *itemParam);
inline constexpr std::uintptr_t ItemParam_HasFurnitureActorFamily_addr = 0x00747B34;

using ItemParam_IsWallMountedFurniture_t = int (*)(const ItemParamRecord *itemParam);
inline constexpr std::uintptr_t ItemParam_IsWallMountedFurniture_addr = 0x0074798C;

using FurnitureItem_CanSupportFurniture_t = int (*)(const ItemID *item);
inline constexpr std::uintptr_t FurnitureItem_CanSupportFurniture_addr = 0x00768448;

using Item_IsCustomDesign_t = int (*)(const ItemID *item);
inline constexpr std::uintptr_t Item_IsCustomDesign_addr = 0x0076A390;

using Field_GetWallPlacementSideAtCell_t = unsigned int (*)(int x, int z, int layer);
inline constexpr std::uintptr_t Field_GetWallPlacementSideAtCell_addr = 0x005CD50C;

using Room_GetFurnitureActorCapacity_t = unsigned int (*)(unsigned int room_id);
inline constexpr std::uintptr_t Room_GetFurnitureActorCapacity_addr = 0x005B371C;

using Field_GetMapManager_t = int (*)();
inline constexpr std::uintptr_t Field_GetMapManager_addr = 0x006A53DC;

using AcFtr_FindCurrentAnchor_t = int (*)(const AcnlFurnitureLifecyclePrefix_F016 *actor, int *x, int *z, const float *positionOverride, const std::uint16_t *rotation);
inline constexpr std::uintptr_t AcFtr_FindCurrentAnchor_addr = 0x00750A38;

using vc_UPDATE_t = void (*)(void *player);
inline constexpr std::uintptr_t vc_UPDATE_addr = 0x00689DDC;

using PlayerModel_ctor_t = int (*)(struct PlayerModel *pm);
inline constexpr std::uintptr_t PlayerModel_ctor_addr = 0x001D3854;

using PlayerModel_dtor_t = int (*)(struct PlayerModel *pm);
inline constexpr std::uintptr_t PlayerModel_dtor_addr = 0x001D3980;

using PlayerModel_CreateStep_t = int (*)(struct PlayerModel *pm, const struct PlayerLookRecord *look, int isBoy, int a4, int miiMask, int bothFaces, int onlineIndex);
inline constexpr std::uintptr_t PlayerModel_CreateStep_addr = 0x001CF0D8;

using PlayerModel_SetMatrix_t = int (*)(struct PlayerModel *pm, const float *mtx3x4);
inline constexpr std::uintptr_t PlayerModel_SetMatrix_addr = 0x001CEC10;

using PlayerModel_CalcAnim_t = unsigned int (*)(struct PlayerModel *pm, int updateBody, int a3);
inline constexpr std::uintptr_t PlayerModel_CalcAnim_addr = 0x001CE8D8;

using PlayerModel_UpdateAnims_t = int (*)(struct PlayerModel *pm);
inline constexpr std::uintptr_t PlayerModel_UpdateAnims_addr = 0x001D2BE8;

using PlayerModel_UpdateWorld_t = int (*)(struct PlayerModel *pm);
inline constexpr std::uintptr_t PlayerModel_UpdateWorld_addr = 0x001D33FC;

using PlayerModel_UpdateAndQueueParts_t = int (*)(struct PlayerModel *pm);
inline constexpr std::uintptr_t PlayerModel_UpdateAndQueueParts_addr = 0x001D2CCC;

using HumanModel_DestroyBody_t = int (*)(struct PlayerModel *pm);
inline constexpr std::uintptr_t HumanModel_DestroyBody_addr = 0x001AC1E8;

using BankTable_Acquire_t = int (*)(struct BankTable *table, struct BankHandle *handle);
inline constexpr std::uintptr_t BankTable_Acquire_addr = 0x002137CC;

using BankTable_Release_t = int (*)(struct BankTable *table, struct BankHandle *handle);
inline constexpr std::uintptr_t BankTable_Release_addr = 0x002138FC;

using PlayerFaceSlot_RequestLoad_t = int (*)(struct PlayerFaceSlot *slot, const struct PlayerLookRecord *look, int isBoy, int variant);
inline constexpr std::uintptr_t PlayerFaceSlot_RequestLoad_addr = 0x002711AC;

using PlayerFaceSlot_Unload_t = int (*)(struct PlayerFaceSlot *slot);
inline constexpr std::uintptr_t PlayerFaceSlot_Unload_addr = 0x002711A4;

using Render_BeginMenuScene_t = void (*)();
inline constexpr std::uintptr_t Render_BeginMenuScene_addr = 0x004EF5DC;

using Render_EndMenuScene_t = void (*)();
inline constexpr std::uintptr_t Render_EndMenuScene_addr = 0x004EF27C;

using gfx_RenderContext_BindCamera_t = void (*)(struct GfxRenderContext *ctx, struct GfxCamera *camera, int force);
inline constexpr std::uintptr_t gfx_RenderContext_BindCamera_addr = 0x00494D3C;

using LightState_Reset_t = int (*)(void *lightState);
inline constexpr std::uintptr_t LightState_Reset_addr = 0x0049AE18;

using Mem_CopyBytes_t = unsigned int (*)(void *dst, const void *src, unsigned int bytes);
inline constexpr std::uintptr_t Mem_CopyBytes_addr = 0x0012EC54;

using vc_SENDPACKETFUNC_t = int (*)(char index, const void *packet);
inline constexpr std::uintptr_t vc_SENDPACKETFUNC_addr = 0x005C25B4;

// プロトタイプ未設定
inline constexpr std::uintptr_t Net_IsMultiplayer_addr = 0x002FC8BC;

// プロトタイプ未設定
inline constexpr std::uintptr_t NetTransfer_CanQueueForPeer_addr = 0x0061849C;

using NetTransfer_SendSegments_t = int (*)(int manager, unsigned int destination, const void **segmentPtrs, const unsigned int *segmentSizes, unsigned int segmentCount, ACNL_TransferType transferType, int arg7, int enforcePeerMasks, unsigned int preserveSequence);
inline constexpr std::uintptr_t NetTransfer_SendSegments_addr = 0x00616E10;

using Save_PackPlayerMii_t = int (*)(struct AcnlPlayerSave *save);
inline constexpr std::uintptr_t Save_PackPlayerMii_addr = 0x00581FE0;

using Save_UnpackPlayerMii_t = int (*)(struct AcnlPlayerSave *save);
inline constexpr std::uintptr_t Save_UnpackPlayerMii_addr = 0x00582154;

using g_ParentHeap_t = void **;
inline constexpr std::uintptr_t g_ParentHeap_addr = 0x0094CC48;

using g_FgobjProc_t = void *;
inline constexpr std::uintptr_t g_FgobjProc_addr = 0x00948E70;

using g_FgobjRenderCamera_t = CameraViewPrefix;
inline constexpr std::uintptr_t g_FgobjRenderCamera_addr = 0x00ABD380;

using g_GpuCmdPtr_t = unsigned int *;
inline constexpr std::uintptr_t g_GpuCmdPtr_addr = 0x0096EA94;

using g_GpuCmdEnd_t = unsigned int *;
inline constexpr std::uintptr_t g_GpuCmdEnd_addr = 0x0096EA98;

using g_RoomFlagTable_t = unsigned int[165];
inline constexpr std::uintptr_t g_RoomFlagTable_addr = 0x00883328;

using g_PlayerActorSlots_t = void *[4];
inline constexpr std::uintptr_t g_PlayerActorSlots_addr = 0x00AA7994;

using g_ActiveBsMenuItem_t = void *;
inline constexpr std::uintptr_t g_ActiveBsMenuItem_addr = 0x009499EC;

using vc_MAPBOOL_t = std::uint8_t;
inline constexpr std::uintptr_t vc_MAPBOOL_addr = 0x00949C30;

using g_NetGameMgrPtr_t = void *;
inline constexpr std::uintptr_t g_NetGameMgrPtr_addr = 0x0094D644;

using g_CurrentRoomId_t = std::uint8_t;
inline constexpr std::uintptr_t g_CurrentRoomId_addr = 0x0095133A;

using g_VillagerDailyUpdateGuard_t = std::uint8_t;
inline constexpr std::uintptr_t g_VillagerDailyUpdateGuard_addr = 0x00956231;

using g_TextPagePadding_t = u8[4072];
inline constexpr std::uintptr_t g_TextPagePadding_addr = 0x00838018;

using g_TreeHitCounts_t = u32[320];
inline constexpr std::uintptr_t g_TreeHitCounts_addr = 0x009AE504;

using g_DropDataTable_t = DropData[4];
inline constexpr std::uintptr_t g_DropDataTable_addr = 0x009AE15C;

using g_GardenSaveBasePtr_t = AcnlGardenSavePrefix *;
inline constexpr std::uintptr_t g_GardenSaveBasePtr_addr = 0x00955F8C;

using g_LayoutMgr_t = SsysMaLayoutMgr *;
inline constexpr std::uintptr_t g_LayoutMgr_addr = 0x0096FC38;

using g_LayoutAllocator_t = SsysMaAllocator *;
inline constexpr std::uintptr_t g_LayoutAllocator_addr = 0x0096F150;

using vtbl_sead_CtrController_t = SeadCtrControllerVtable;
inline constexpr std::uintptr_t vtbl_sead_CtrController_addr = 0x008FE6F8;

using vtbl_ssys_ma_lyt_Layout_t = SsysMaLayoutNodeVtable;
inline constexpr std::uintptr_t vtbl_ssys_ma_lyt_Layout_addr = 0x00900608;

using vtbl_nw_lyt_Pane_t = NwLytPaneVtable;
inline constexpr std::uintptr_t vtbl_nw_lyt_Pane_addr = 0x008FBE7C;

using vtbl_nw_lyt_Picture_t = NwLytPictureVtable;
inline constexpr std::uintptr_t vtbl_nw_lyt_Picture_addr = 0x008FBFFC;

using vtbl_nw_lyt_TextBox_t = NwLytTextBoxVtable;
inline constexpr std::uintptr_t vtbl_nw_lyt_TextBox_addr = 0x008FC07C;

using vtbl_nw_lyt_Material_t = NwLytMaterialVtable;
inline constexpr std::uintptr_t vtbl_nw_lyt_Material_addr = 0x008FC18C;

using vtbl_nw_lyt_DrawInfo_t = NwLytDrawInfoVtable;
inline constexpr std::uintptr_t vtbl_nw_lyt_DrawInfo_addr = 0x008FC17C;

using vtbl_nw_font_ResFont_t = NwFontResFontVtable;
inline constexpr std::uintptr_t vtbl_nw_font_ResFont_addr = 0x008FCAAC;

using vtbl_nw_font_TagProcessorBase_wchar_t_t = NwFontTagProcessorVtable;
inline constexpr std::uintptr_t vtbl_nw_font_TagProcessorBase_wchar_t_addr = 0x008FCA24;

using g_DefaultWideTagProcessor_t = NwFontTagProcessor;
inline constexpr std::uintptr_t g_DefaultWideTagProcessor_addr = 0x0097C0B4;

using vtbl_sead_ExpHeap_t = SeadExpHeapVtable;
inline constexpr std::uintptr_t vtbl_sead_ExpHeap_addr = 0x008FFEF8;

using vc_MENU_FLAGS_t = MenuFlags;
inline constexpr std::uintptr_t vc_MENU_FLAGS_addr = 0x00949D68;

using g_BsMenuTabCommand_t = std::uint8_t;
inline constexpr std::uintptr_t g_BsMenuTabCommand_addr = 0x00949D24;

using g_BsMenuMapCommand_t = std::uint8_t;
inline constexpr std::uintptr_t g_BsMenuMapCommand_addr = 0x00949D25;

using g_BsMenuSubscreenCommand_t = std::uint8_t;
inline constexpr std::uintptr_t g_BsMenuSubscreenCommand_addr = 0x00949D29;

using g_BsMenuMgr_t = void *;
inline constexpr std::uintptr_t g_BsMenuMgr_addr = 0x00949D4C;

using g_MenuOpenState_t = std::uint8_t;
inline constexpr std::uintptr_t g_MenuOpenState_addr = 0x00949D1E;

using g_MenuInputResult_t = std::uint8_t;
inline constexpr std::uintptr_t g_MenuInputResult_addr = 0x00949D3B;

using g_BsSkb_t = void *;
inline constexpr std::uintptr_t g_BsSkb_addr = 0x0094A654;

using g_BsMenuTabCloseSelectionFlag_t = std::uint8_t;
inline constexpr std::uintptr_t g_BsMenuTabCloseSelectionFlag_addr = 0x00949D88;

using g_BsMenuBg_t = void *;
inline constexpr std::uintptr_t g_BsMenuBg_addr = 0x00949718;

using g_MenuScreenListHead_t = AcnlMenuScreenNodeF006 *;
inline constexpr std::uintptr_t g_MenuScreenListHead_addr = 0x00986500;

using kCatalogListKindFrameTable_t = const float[11];
inline constexpr std::uintptr_t kCatalogListKindFrameTable_addr = 0x00848B18;

using g_UiLayoutAllocator_t = SsysMaAllocator *;
inline constexpr std::uintptr_t g_UiLayoutAllocator_addr = 0x0096FC3C;

using g_UiResourceAllocator_t = SsysMaAllocator *;
inline constexpr std::uintptr_t g_UiResourceAllocator_addr = 0x0096FC40;

using g_UiResourceLoadAlignment_t = int;
inline constexpr std::uintptr_t g_UiResourceLoadAlignment_addr = 0x0096FC2C;

using g_GraphicMemoryMgr_t = T022_GraphicMemoryMgrPrefix *;
inline constexpr std::uintptr_t g_GraphicMemoryMgr_addr = 0x0096F304;

using g_FontMgr_t = void *;
inline constexpr std::uintptr_t g_FontMgr_addr = 0x0094C9C8;

using vc_DATAPOINTER_t = void *;
inline constexpr std::uintptr_t vc_DATAPOINTER_addr = 0x00957ED4;

using g_BsTimeBelWindow_t = void *;
inline constexpr std::uintptr_t g_BsTimeBelWindow_addr = 0x0094A720;

using g_TouchState_t = AcnlTouchState;
inline constexpr std::uintptr_t g_TouchState_addr = 0x00ACF6E0;

using g_SeadControllerMgr_t = SeadControllerMgrPrefix *;
inline constexpr std::uintptr_t g_SeadControllerMgr_addr = 0x0096F2EC;

using g_BaseMgr_t = void *;
inline constexpr std::uintptr_t g_BaseMgr_addr = 0x0096F2A4;

using vc_CAMERA1_t = AcnlRoomCameraPrefix *;
inline constexpr std::uintptr_t vc_CAMERA1_addr = 0x0094A880;

using g_BsStrcMgr_t = void *;
inline constexpr std::uintptr_t g_BsStrcMgr_addr = 0x0094A6C0;

using g_BsStrcMgrParentHeap_t = SeadExpHeapPrefix *;
inline constexpr std::uintptr_t g_BsStrcMgrParentHeap_addr = 0x0094CC68;

using vc_U0DATA_t = const std::uint16_t[3];
inline constexpr std::uintptr_t vc_U0DATA_addr = 0x0096FC06;

using kNpcHouseBuildingIdTable_t = const std::uint8_t[10];
inline constexpr std::uintptr_t kNpcHouseBuildingIdTable_addr = 0x008887A0;

using g_BsShadowMapMgr_t = void *;
inline constexpr std::uintptr_t g_BsShadowMapMgr_addr = 0x0094A44C;

using g_BsShadowMapCommands_t = BsShadowMapCommandEntry *;
inline constexpr std::uintptr_t g_BsShadowMapCommands_addr = 0x0094A458;

using g_RoomDataTable_t = unsigned int[42];
inline constexpr std::uintptr_t g_RoomDataTable_addr = 0x009AEA04;

using g_BsStrcBridgeSpawnLift_t = float;
inline constexpr std::uintptr_t g_BsStrcBridgeSpawnLift_addr = 0x006DE560;

using g_FieldOccupancyLayers_t = std::uint8_t *[4];
inline constexpr std::uintptr_t g_FieldOccupancyLayers_addr = 0x00AB1DE4;

using kFieldAttrCanPlantFlowerTable_t = const std::uint8_t[255];
inline constexpr std::uintptr_t kFieldAttrCanPlantFlowerTable_addr = 0x00957A35;

using kBuildingNameMessageIndexTable_t = const std::int8_t[252];
inline constexpr std::uintptr_t kBuildingNameMessageIndexTable_addr = 0x00887B94;

using kFgobjDrawFuncTable_t = FgobjDrawFuncPmf[2];
inline constexpr std::uintptr_t kFgobjDrawFuncTable_addr = 0x00948F90;

using vc_NUMBERS_t = TextInputConstraintFlags;
inline constexpr std::uintptr_t vc_NUMBERS_addr = 0x00AD0158;

using g_OpeningScreenId_t = std::uint16_t;
inline constexpr std::uintptr_t g_OpeningScreenId_addr = 0x00948486;

using g_MenuScreenIdTable_t = std::uint16_t[140];
inline constexpr std::uintptr_t g_MenuScreenIdTable_addr = 0x009863E4;

using g_SoundMgr_t = SoundMgr *;
inline constexpr std::uintptr_t g_SoundMgr_addr = 0x00947080;

using g_BsMenuRoomLightSwitch_t = BsMenuRoomLightSwitch_T022 *;
inline constexpr std::uintptr_t g_BsMenuRoomLightSwitch_addr = 0x0094A02C;

using g_BsCharRoomViewMgr_t = T022_RoomViewSurfacePrefix *;
inline constexpr std::uintptr_t g_BsCharRoomViewMgr_addr = 0x00948DEC;

using g_BsPlayerMgr_t = void *;
inline constexpr std::uintptr_t g_BsPlayerMgr_addr = 0x0094A374;

using g_EmptyItem_t = ItemID;
inline constexpr std::uintptr_t g_EmptyItem_addr = 0x00955FF4;

using g_RenderActiveScene_t = std::uint8_t;
inline constexpr std::uintptr_t g_RenderActiveScene_addr = 0x0094CA2C;

using g_RenderContext_t = GfxRenderContext *;
inline constexpr std::uintptr_t g_RenderContext_addr = 0x0094CA44;

using g_CurrentSceneCamera_t = GfxCamera *;
inline constexpr std::uintptr_t g_CurrentSceneCamera_addr = 0x0094CA58;

using g_GfxColorWriteAccess_t = unsigned int;
inline constexpr std::uintptr_t g_GfxColorWriteAccess_addr = 0x0096F088;

using g_GfxDepthReadAccess_t = unsigned int;
inline constexpr std::uintptr_t g_GfxDepthReadAccess_addr = 0x0096F08C;

using g_GfxDepthWriteAccess_t = unsigned int;
inline constexpr std::uintptr_t g_GfxDepthWriteAccess_addr = 0x0096F090;

inline constexpr std::uintptr_t g3d_FuncNode_vtable = 0x008FCF10;

inline constexpr std::uintptr_t sead_SafeStringBase_char_vtable = 0x008FEC00;

inline constexpr std::uintptr_t BsMenuItem_vtable = 0x008E5220;

inline constexpr std::uintptr_t script_WordRes_vtable = 0x00904954;

inline constexpr std::uintptr_t InstSelect_8_vtable = 0x008E54B4;

inline constexpr std::uintptr_t script_WordPtr_vtable = 0x0090491C;

inline constexpr std::uintptr_t BsMenuMapVillage_vtable = 0x008EBA24;

inline constexpr std::uintptr_t BsMenuChat_vtable = 0x008E5120;

inline constexpr std::uintptr_t BsMenuChest_vtable = 0x008E5BB0;

inline constexpr std::uintptr_t ChangeStockItem_vtable = 0x008EAB34;

inline constexpr std::uintptr_t BsMenuRoomLightSwitch_vtable = 0x008EF3A8;

inline constexpr std::uintptr_t BsCharRoomViewMgr_vtable = 0x008EC71C;

inline constexpr std::uintptr_t nw_gfx_AmbientLight_vtable = 0x008FB6B4;

inline constexpr std::uintptr_t nw_gfx_FragmentLight_vtable = 0x008FB7A4;

inline constexpr std::uintptr_t nw_gfx_HemiSphereLight_vtable = 0x008FB8FC;

inline constexpr std::uintptr_t TabChangeState_addr = 0x0081B41C;
inline constexpr std::uint32_t TabChangeState_len = 16;
inline constexpr std::uint32_t TabChangeState_crc32 = 0x9B50D913;

inline constexpr std::uintptr_t FrameDispatch_addr = 0x001B721C;
inline constexpr std::uint32_t FrameDispatch_len = 16;
inline constexpr std::uint32_t FrameDispatch_crc32 = 0x92DE8A91;

inline constexpr std::uintptr_t InputPadRead_addr = 0x003534C8;
inline constexpr std::uint32_t InputPadRead_len = 16;
inline constexpr std::uint32_t InputPadRead_crc32 = 0xF58178F8;

inline constexpr std::uintptr_t InputControllerCalc_addr = 0x0053CDE8;
inline constexpr std::uint32_t InputControllerCalc_len = 16;
inline constexpr std::uint32_t InputControllerCalc_crc32 = 0xB77ADF3C;

inline constexpr std::uintptr_t KeepSetItem_addr = 0x002FC950;
inline constexpr std::uint32_t KeepSetItem_len = 16;
inline constexpr std::uint32_t KeepSetItem_crc32 = 0x9BA5F1CD;

inline constexpr std::uintptr_t ItemNameResolve_addr = 0x0056D274;
inline constexpr std::uint32_t ItemNameResolve_len = 16;
inline constexpr std::uint32_t ItemNameResolve_crc32 = 0x4E813A66;

inline constexpr std::uintptr_t HiddenIconSet_addr = 0x002B8EAC;
inline constexpr std::uint32_t HiddenIconSet_len = 4;
inline constexpr std::uint32_t HiddenIconSet_crc32 = 0xB8CF3BCC;

inline constexpr std::uintptr_t HiddenIconDtor_addr = 0x002B99D0;
inline constexpr std::uint32_t HiddenIconDtor_len = 4;
inline constexpr std::uint32_t HiddenIconDtor_crc32 = 0xF83B0570;

inline constexpr std::uintptr_t HiddenIconDelete_addr = 0x002B9978;
inline constexpr std::uint32_t HiddenIconDelete_len = 4;
inline constexpr std::uint32_t HiddenIconDelete_crc32 = 0xF83B0570;

inline constexpr std::uintptr_t CatalogScrollDrag_addr = 0x00298664;
inline constexpr std::uint32_t CatalogScrollDrag_len = 16;
inline constexpr std::uint32_t CatalogScrollDrag_crc32 = 0x5770D57F;

inline constexpr std::uintptr_t InventoryBuild_addr = 0x0019B7B0;
inline constexpr std::uint32_t InventoryBuild_len = 4;
inline constexpr std::uint32_t InventoryBuild_crc32 = 0x25180375;

inline constexpr std::uintptr_t InventoryRowCount_addr = 0x005E3D48;
inline constexpr std::uint32_t InventoryRowCount_len = 4;
inline constexpr std::uint32_t InventoryRowCount_crc32 = 0xC31DF273;

inline constexpr std::uintptr_t InventoryRowCopy_addr = 0x005E3D1C;
inline constexpr std::uint32_t InventoryRowCopy_len = 4;
inline constexpr std::uint32_t InventoryRowCopy_crc32 = 0xBBE700CB;

inline constexpr std::uintptr_t InventoryRowCommit_addr = 0x005E3D10;
inline constexpr std::uint32_t InventoryRowCommit_len = 4;
inline constexpr std::uint32_t InventoryRowCommit_crc32 = 0xAA667347;

inline constexpr std::uintptr_t InventoryDecide_addr = 0x0019ED80;
inline constexpr std::uint32_t InventoryDecide_len = 4;
inline constexpr std::uint32_t InventoryDecide_crc32 = 0x2F862E7F;

inline constexpr std::uintptr_t ChatSend_addr = 0x00522D40;
inline constexpr std::uint32_t ChatSend_len = 32;
inline constexpr std::uint32_t ChatSend_crc32 = 0xBDB3D7AC;

inline constexpr std::uintptr_t ChatReturnWait_addr = 0x0057D720;
inline constexpr std::uint32_t ChatReturnWait_len = 4;
inline constexpr std::uint32_t ChatReturnWait_crc32 = 0x2F862E7F;

inline constexpr std::uintptr_t KeyboardWait_addr = 0x0057B778;
inline constexpr std::uint32_t KeyboardWait_len = 4;
inline constexpr std::uint32_t KeyboardWait_crc32 = 0x393EA005;

inline constexpr std::uintptr_t KeyboardInputChar_addr = 0x005216FC;
inline constexpr std::uint32_t KeyboardInputChar_len = 4;
inline constexpr std::uint32_t KeyboardInputChar_crc32 = 0xBBE700CB;

inline constexpr std::uintptr_t KeyboardBackspace_addr = 0x005226EC;
inline constexpr std::uint32_t KeyboardBackspace_len = 4;
inline constexpr std::uint32_t KeyboardBackspace_crc32 = 0x2F862E7F;

inline constexpr std::uintptr_t KeyboardUpdateButtons_addr = 0x004FD7B0;
inline constexpr std::uint32_t KeyboardUpdateButtons_len = 4;
inline constexpr std::uint32_t KeyboardUpdateButtons_crc32 = 0x2B0B52CD;

inline constexpr std::uintptr_t ClosetCtor_addr = 0x001C42D4;
inline constexpr std::uint32_t ClosetCtor_len = 4;
inline constexpr std::uint32_t ClosetCtor_crc32 = 0xC31DF273;

inline constexpr std::uintptr_t ClosetPocketRead_addr = 0x00723878;
inline constexpr std::uint32_t ClosetPocketRead_len = 4;
inline constexpr std::uint32_t ClosetPocketRead_crc32 = 0x9DBD82A1;

inline constexpr std::uintptr_t ClosetWriteItem_addr = 0x001C4238;
inline constexpr std::uint32_t ClosetWriteItem_len = 4;
inline constexpr std::uint32_t ClosetWriteItem_crc32 = 0xC31DF273;

inline constexpr std::uintptr_t ClosetPageStep_addr = 0x00267A54;
inline constexpr std::uint32_t ClosetPageStep_len = 4;
inline constexpr std::uint32_t ClosetPageStep_crc32 = 0xC31DF273;

inline constexpr std::uintptr_t PocketTrashWait_addr = 0x0019CB74;
inline constexpr std::uint32_t PocketTrashWait_len = 4;
inline constexpr std::uint32_t PocketTrashWait_crc32 = 0x25180375;

inline constexpr std::uintptr_t PocketTrashUpdate_addr = 0x0019FC58;
inline constexpr std::uint32_t PocketTrashUpdate_len = 4;
inline constexpr std::uint32_t PocketTrashUpdate_crc32 = 0x393EA005;

inline constexpr std::uintptr_t PocketTrashDispose_addr = 0x0019FF4C;
inline constexpr std::uint32_t PocketTrashDispose_len = 4;
inline constexpr std::uint32_t PocketTrashDispose_crc32 = 0xC31DF273;

inline constexpr std::uintptr_t RoomCameraApply_addr = 0x001A5124;
inline constexpr std::uint32_t RoomCameraApply_len = 4;
inline constexpr std::uint32_t RoomCameraApply_crc32 = 0x2F862E7F;

inline constexpr std::uintptr_t RoomCameraControl_addr = 0x001A386C;
inline constexpr std::uint32_t RoomCameraControl_len = 4;
inline constexpr std::uint32_t RoomCameraControl_crc32 = 0x2F862E7F;

inline constexpr std::uintptr_t EditorFadeDraw_addr = 0x004D7174;
inline constexpr std::uint32_t EditorFadeDraw_len = 4;
inline constexpr std::uint32_t EditorFadeDraw_crc32 = 0xC31DF273;

inline constexpr std::uintptr_t LateDraw_addr = 0x004EF1B0;
inline constexpr std::uint32_t LateDraw_len = 4;
inline constexpr std::uint32_t LateDraw_crc32 = 0x38073BAC;

inline constexpr std::uintptr_t LayoutTopEntry_addr = 0x00566DF8;
inline constexpr std::uint32_t LayoutTopEntry_len = 16;
inline constexpr std::uint32_t LayoutTopEntry_crc32 = 0xC0033266;

inline constexpr std::uintptr_t LayoutBottomEntry_addr = 0x00568F98;
inline constexpr std::uint32_t LayoutBottomEntry_len = 16;
inline constexpr std::uint32_t LayoutBottomEntry_crc32 = 0x38F20DB7;

inline constexpr std::uintptr_t GpuPropertyEntry_addr = 0x00127EDC;
inline constexpr std::uint32_t GpuPropertyEntry_len = 16;
inline constexpr std::uint32_t GpuPropertyEntry_crc32 = 0x909B8572;

inline constexpr std::uintptr_t GpuCreateEntry_addr = 0x00121B34;
inline constexpr std::uint32_t GpuCreateEntry_len = 16;
inline constexpr std::uint32_t GpuCreateEntry_crc32 = 0x1138EC2A;

inline constexpr std::uintptr_t GpuSelectEntry_addr = 0x001216BC;
inline constexpr std::uint32_t GpuSelectEntry_len = 16;
inline constexpr std::uint32_t GpuSelectEntry_crc32 = 0x3F4C5335;

inline constexpr std::uintptr_t GpuStorageEntry_addr = 0x00121988;
inline constexpr std::uint32_t GpuStorageEntry_len = 16;
inline constexpr std::uint32_t GpuStorageEntry_crc32 = 0xA859D78C;

inline constexpr std::uintptr_t GpuDestroyEntry_addr = 0x00127D98;
inline constexpr std::uint32_t GpuDestroyEntry_len = 16;
inline constexpr std::uint32_t GpuDestroyEntry_crc32 = 0x92C31303;

inline constexpr std::uintptr_t LayoutAllocateEntry_addr = 0x00569B54;
inline constexpr std::uint32_t LayoutAllocateEntry_len = 16;
inline constexpr std::uint32_t LayoutAllocateEntry_crc32 = 0xB9B101E8;

inline constexpr std::uintptr_t LayoutFreeEntry_addr = 0x00569B44;
inline constexpr std::uint32_t LayoutFreeEntry_len = 16;
inline constexpr std::uint32_t LayoutFreeEntry_crc32 = 0x8CC1F8F9;

inline constexpr std::uintptr_t LayoutRecordEntry_addr = 0x005686D4;
inline constexpr std::uint32_t LayoutRecordEntry_len = 16;
inline constexpr std::uint32_t LayoutRecordEntry_crc32 = 0x991F6C1C;

inline constexpr std::uintptr_t LayoutReplayEntry_addr = 0x005682DC;
inline constexpr std::uint32_t LayoutReplayEntry_len = 16;
inline constexpr std::uint32_t LayoutReplayEntry_crc32 = 0xC6C2DDE5;

inline constexpr std::uintptr_t LayoutAddEntry_addr = 0x0056928C;
inline constexpr std::uint32_t LayoutAddEntry_len = 16;
inline constexpr std::uint32_t LayoutAddEntry_crc32 = 0xD672CD75;

inline constexpr std::uintptr_t LayoutProjectionEntry_addr = 0x00567BC0;
inline constexpr std::uint32_t LayoutProjectionEntry_len = 16;
inline constexpr std::uint32_t LayoutProjectionEntry_crc32 = 0x16D02DC7;

inline constexpr std::uintptr_t TextBatchInitEntry_addr = 0x004D76BC;
inline constexpr std::uint32_t TextBatchInitEntry_len = 16;
inline constexpr std::uint32_t TextBatchInitEntry_crc32 = 0x5E9A8CD3;

inline constexpr std::uintptr_t TextBufferBytesEntry_addr = 0x004D5480;
inline constexpr std::uint32_t TextBufferBytesEntry_len = 16;
inline constexpr std::uint32_t TextBufferBytesEntry_crc32 = 0xEB17487B;

inline constexpr std::uintptr_t PictureDrawEntry_addr = 0x0073CB58;
inline constexpr std::uint32_t PictureDrawEntry_len = 32;
inline constexpr std::uint32_t PictureDrawEntry_crc32 = 0x3C0D5FFA;

inline constexpr std::uintptr_t FlushBatchEntry_addr = 0x004B8360;
inline constexpr std::uint32_t FlushBatchEntry_len = 32;
inline constexpr std::uint32_t FlushBatchEntry_crc32 = 0xF0F18EEB;

inline constexpr std::uintptr_t PatchWall0_addr = 0x0064F03C;
inline constexpr std::uint32_t PatchWall0_len = 4;
inline constexpr std::uint32_t PatchWall0_crc32 = 0x5A0DDF02;

inline constexpr std::uintptr_t PatchWall1_addr = 0x0064F19C;
inline constexpr std::uint32_t PatchWall1_len = 4;
inline constexpr std::uint32_t PatchWall1_crc32 = 0x867FCA02;

inline constexpr std::uintptr_t PatchWall2_addr = 0x0064F1B4;
inline constexpr std::uint32_t PatchWall2_len = 4;
inline constexpr std::uint32_t PatchWall2_crc32 = 0x3050A1F9;

inline constexpr std::uintptr_t PatchFlower0_addr = 0x00596890;
inline constexpr std::uint32_t PatchFlower0_len = 4;
inline constexpr std::uint32_t PatchFlower0_crc32 = 0xD5F6623D;

inline constexpr std::uintptr_t PatchTrap0_addr = 0x00659160;
inline constexpr std::uint32_t PatchTrap0_len = 4;
inline constexpr std::uint32_t PatchTrap0_crc32 = 0x035DE6AE;

inline constexpr std::uintptr_t PatchTrap1_addr = 0x006774DC;
inline constexpr std::uint32_t PatchTrap1_len = 4;
inline constexpr std::uint32_t PatchTrap1_crc32 = 0x8E7E5185;

inline constexpr std::uintptr_t PatchBedHead0_addr = 0x0020C6D8;
inline constexpr std::uint32_t PatchBedHead0_len = 4;
inline constexpr std::uint32_t PatchBedHead0_crc32 = 0xCDF6EF86;

inline constexpr std::uintptr_t PatchTrample0_addr = 0x00596920;
inline constexpr std::uint32_t PatchTrample0_len = 4;
inline constexpr std::uint32_t PatchTrample0_crc32 = 0x0E1E7958;

inline constexpr std::uintptr_t PatchTrample1_addr = 0x00596870;
inline constexpr std::uint32_t PatchTrample1_len = 4;
inline constexpr std::uint32_t PatchTrample1_crc32 = 0x2FF7667C;

inline constexpr std::uintptr_t PatchTrample2_addr = 0x0059689C;
inline constexpr std::uint32_t PatchTrample2_len = 4;
inline constexpr std::uint32_t PatchTrample2_crc32 = 0x8D84E93E;

inline constexpr std::uintptr_t PatchTrample3_addr = 0x005968D0;
inline constexpr std::uint32_t PatchTrample3_len = 4;
inline constexpr std::uint32_t PatchTrample3_crc32 = 0x649A4103;

inline constexpr std::uintptr_t PatchTrample4_addr = 0x005968D8;
inline constexpr std::uint32_t PatchTrample4_len = 4;
inline constexpr std::uint32_t PatchTrample4_crc32 = 0x66DB617F;

inline constexpr std::uintptr_t PatchTrample5_addr = 0x005968E4;
inline constexpr std::uint32_t PatchTrample5_len = 4;
inline constexpr std::uint32_t PatchTrample5_crc32 = 0x4CB28129;

inline constexpr std::uintptr_t PatchDig0_addr = 0x00595B00;
inline constexpr std::uint32_t PatchDig0_len = 4;
inline constexpr std::uint32_t PatchDig0_crc32 = 0xA2D4D157;

inline constexpr std::uintptr_t PatchDig1_addr = 0x00598294;
inline constexpr std::uint32_t PatchDig1_len = 4;
inline constexpr std::uint32_t PatchDig1_crc32 = 0x4B0F2794;

inline constexpr std::uintptr_t PatchDig2_addr = 0x00598478;
inline constexpr std::uint32_t PatchDig2_len = 4;
inline constexpr std::uint32_t PatchDig2_crc32 = 0xF08CA6B4;

inline constexpr std::uintptr_t PatchDig3_addr = 0x005984EC;
inline constexpr std::uint32_t PatchDig3_len = 4;
inline constexpr std::uint32_t PatchDig3_crc32 = 0xEC802E17;

inline constexpr std::uintptr_t PatchDig4_addr = 0x00598550;
inline constexpr std::uint32_t PatchDig4_len = 4;
inline constexpr std::uint32_t PatchDig4_crc32 = 0x44C31810;

inline constexpr std::uintptr_t PatchDig5_addr = 0x00662E88;
inline constexpr std::uint32_t PatchDig5_len = 4;
inline constexpr std::uint32_t PatchDig5_crc32 = 0x0B5E5397;

inline constexpr std::uintptr_t PatchDig6_addr = 0x00663294;
inline constexpr std::uint32_t PatchDig6_len = 4;
inline constexpr std::uint32_t PatchDig6_crc32 = 0xA417B1D3;

inline constexpr std::uintptr_t PatchDig7_addr = 0x00680F10;
inline constexpr std::uint32_t PatchDig7_len = 4;
inline constexpr std::uint32_t PatchDig7_crc32 = 0xAE2CD666;

inline constexpr std::uintptr_t PatchDig8_addr = 0x005982C4;
inline constexpr std::uint32_t PatchDig8_len = 4;
inline constexpr std::uint32_t PatchDig8_crc32 = 0x0C5F5924;

inline constexpr std::uintptr_t PatchLookUp0_addr = 0x0064C594;
inline constexpr std::uint32_t PatchLookUp0_len = 4;
inline constexpr std::uint32_t PatchLookUp0_crc32 = 0x3823E6F4;

inline constexpr std::uintptr_t PatchShop0_addr = 0x003093BC;
inline constexpr std::uint32_t PatchShop0_len = 4;
inline constexpr std::uint32_t PatchShop0_crc32 = 0xB640D037;

inline constexpr std::uintptr_t PatchShop1_addr = 0x007102C8;
inline constexpr std::uint32_t PatchShop1_len = 4;
inline constexpr std::uint32_t PatchShop1_crc32 = 0xB640D037;

inline constexpr std::uintptr_t PatchShop2_addr = 0x00710380;
inline constexpr std::uint32_t PatchShop2_len = 4;
inline constexpr std::uint32_t PatchShop2_crc32 = 0xB640D037;

inline constexpr std::uintptr_t PatchShop3_addr = 0x00712664;
inline constexpr std::uint32_t PatchShop3_len = 4;
inline constexpr std::uint32_t PatchShop3_crc32 = 0xB640D037;

inline constexpr std::uintptr_t PatchShop4_addr = 0x0071BBE0;
inline constexpr std::uint32_t PatchShop4_len = 4;
inline constexpr std::uint32_t PatchShop4_crc32 = 0xB640D037;

inline constexpr std::uintptr_t PatchShop5_addr = 0x00710000;
inline constexpr std::uint32_t PatchShop5_len = 4;
inline constexpr std::uint32_t PatchShop5_crc32 = 0xB640D037;

inline constexpr std::uintptr_t PatchShop6_addr = 0x0071DE08;
inline constexpr std::uint32_t PatchShop6_len = 4;
inline constexpr std::uint32_t PatchShop6_crc32 = 0xB640D037;

inline constexpr std::uintptr_t PatchShop7_addr = 0x0071684C;
inline constexpr std::uint32_t PatchShop7_len = 4;
inline constexpr std::uint32_t PatchShop7_crc32 = 0xB640D037;

inline constexpr std::uintptr_t PatchShop8_addr = 0x00716BF8;
inline constexpr std::uint32_t PatchShop8_len = 4;
inline constexpr std::uint32_t PatchShop8_crc32 = 0xB640D037;

inline constexpr std::uintptr_t PatchText0_addr = 0x005F8278;
inline constexpr std::uint32_t PatchText0_len = 4;
inline constexpr std::uint32_t PatchText0_crc32 = 0x0D80C792;

inline constexpr std::uintptr_t PatchFps0_addr = 0x0054C6E8;
inline constexpr std::uint32_t PatchFps0_len = 4;
inline constexpr std::uint32_t PatchFps0_crc32 = 0xA9629FF0;

inline constexpr std::uintptr_t PatchTree0_addr = 0x0059BBB0;
inline constexpr std::uint32_t PatchTree0_len = 4;
inline constexpr std::uint32_t PatchTree0_crc32 = 0x97E5B936;

inline constexpr std::uintptr_t PatchDig30_addr = 0x005A09EC;
inline constexpr std::uint32_t PatchDig30_len = 4;
inline constexpr std::uint32_t PatchDig30_crc32 = 0x8314B55F;

inline constexpr std::uintptr_t PatchDig31_addr = 0x0065BD58;
inline constexpr std::uint32_t PatchDig31_len = 4;
inline constexpr std::uint32_t PatchDig31_crc32 = 0x11900BAC;

inline constexpr std::uintptr_t PatchDig32_addr = 0x0065BDEC;
inline constexpr std::uint32_t PatchDig32_len = 4;
inline constexpr std::uint32_t PatchDig32_crc32 = 0x37C32C10;

inline constexpr std::uintptr_t PatchDig33_addr = 0x0065BD2C;
inline constexpr std::uint32_t PatchDig33_len = 4;
inline constexpr std::uint32_t PatchDig33_crc32 = 0xAA0AB6B5;

inline constexpr std::uintptr_t WeatherInstruction_addr = 0x0062E728;
inline constexpr std::uint32_t WeatherInstruction_len = 4;
inline constexpr std::uint32_t WeatherInstruction_crc32 = 0xD72C264C;

inline constexpr std::uintptr_t SaveDecryptEntry_addr = 0x00303530;
inline constexpr std::uint32_t SaveDecryptEntry_len = 4;
inline constexpr std::uint32_t SaveDecryptEntry_crc32 = 0xF83B0570;

inline constexpr std::uintptr_t SaveEncryptEntry_addr = 0x00303404;
inline constexpr std::uint32_t SaveEncryptEntry_len = 4;
inline constexpr std::uint32_t SaveEncryptEntry_crc32 = 0xC31DF273;

inline constexpr std::uintptr_t SavePlayerEntry_addr = 0x002FEB60;
inline constexpr std::uint32_t SavePlayerEntry_len = 4;
inline constexpr std::uint32_t SavePlayerEntry_crc32 = 0xF83B0570;

inline constexpr std::uintptr_t LocalIndexEntry_addr = 0x00305F6C;
inline constexpr std::uint32_t LocalIndexEntry_len = 4;
inline constexpr std::uint32_t LocalIndexEntry_crc32 = 0x889FC869;

inline constexpr std::uintptr_t LocalActorEntry_addr = 0x005C27D8;
inline constexpr std::uint32_t LocalActorEntry_len = 4;
inline constexpr std::uint32_t LocalActorEntry_crc32 = 0x2D9EA6DD;

inline constexpr std::uintptr_t WorldCoordsEntry_addr = 0x005BFCE4;
inline constexpr std::uint32_t WorldCoordsEntry_len = 4;
inline constexpr std::uint32_t WorldCoordsEntry_crc32 = 0xC31DF273;

inline constexpr std::uintptr_t CopyStateEntry_addr = 0x006561F0;
inline constexpr std::uint32_t CopyStateEntry_len = 4;
inline constexpr std::uint32_t CopyStateEntry_crc32 = 0xC31DF273;

inline constexpr std::uintptr_t PackXZEntry_addr = 0x005D3504;
inline constexpr std::uint32_t PackXZEntry_len = 4;
inline constexpr std::uint32_t PackXZEntry_crc32 = 0x9A327F54;

inline constexpr std::uintptr_t SetStateEntry_addr = 0x0064C688;
inline constexpr std::uint32_t SetStateEntry_len = 4;
inline constexpr std::uint32_t SetStateEntry_crc32 = 0x393EA005;

inline constexpr std::uintptr_t FaintEntry_addr = 0x00676284;
inline constexpr std::uint32_t FaintEntry_len = 4;
inline constexpr std::uint32_t FaintEntry_crc32 = 0x2F862E7F;

inline constexpr std::uintptr_t GetTileEntry_addr = 0x002FEE38;
inline constexpr std::uint32_t GetTileEntry_len = 4;
inline constexpr std::uint32_t GetTileEntry_crc32 = 0x25180375;

inline constexpr std::uintptr_t KeepBushCaller_addr = 0x003159F2;
inline constexpr std::uint32_t KeepBushCaller_len = 4;
inline constexpr std::uint32_t KeepBushCaller_crc32 = 0x62EACA23;

inline constexpr std::uintptr_t KeepSaplingCaller0_addr = 0x00315A7A;
inline constexpr std::uint32_t KeepSaplingCaller0_len = 4;
inline constexpr std::uint32_t KeepSaplingCaller0_crc32 = 0xCD7CD869;

inline constexpr std::uintptr_t KeepSaplingCaller1_addr = 0x00315B08;
inline constexpr std::uint32_t KeepSaplingCaller1_len = 4;
inline constexpr std::uint32_t KeepSaplingCaller1_crc32 = 0xF5DC1D64;

inline constexpr std::uintptr_t KeepItem3Caller_addr = 0x00316392;
inline constexpr std::uint32_t KeepItem3Caller_len = 4;
inline constexpr std::uint32_t KeepItem3Caller_crc32 = 0x3DBF475A;

inline constexpr std::uintptr_t KeepItem4Caller_addr = 0x00316412;
inline constexpr std::uint32_t KeepItem4Caller_len = 4;
inline constexpr std::uint32_t KeepItem4Caller_crc32 = 0xCDC6085F;

inline constexpr std::uintptr_t KeepFootprint_addr = 0x0052734C;
inline constexpr std::uint32_t KeepFootprint_len = 4;
inline constexpr std::uint32_t KeepFootprint_crc32 = 0xE4FA69DE;

inline constexpr std::uintptr_t KeepDelete_addr = 0x006FA8A8;
inline constexpr std::uint32_t KeepDelete_len = 4;
inline constexpr std::uint32_t KeepDelete_crc32 = 0x69B5D338;

inline constexpr std::uintptr_t CurrentSaveEntry_addr = 0x002FB900;
inline constexpr std::uint32_t CurrentSaveEntry_len = 4;
inline constexpr std::uint32_t CurrentSaveEntry_crc32 = 0xF83B0570;

inline constexpr std::uintptr_t GardenEntry_addr = 0x002FB354;
inline constexpr std::uint32_t GardenEntry_len = 4;
inline constexpr std::uint32_t GardenEntry_crc32 = 0x889FC869;

inline constexpr std::uintptr_t SlotIndexEntry_addr = 0x00309F18;
inline constexpr std::uint32_t SlotIndexEntry_len = 4;
inline constexpr std::uint32_t SlotIndexEntry_crc32 = 0xBBE700CB;

inline constexpr std::uintptr_t RoomManagerEntry_addr = 0x00308110;
inline constexpr std::uint32_t RoomManagerEntry_len = 4;
inline constexpr std::uint32_t RoomManagerEntry_crc32 = 0x07FD5F3E;

inline constexpr std::uintptr_t DailyUpdateEntry_addr = 0x0030C994;
inline constexpr std::uint32_t DailyUpdateEntry_len = 4;
inline constexpr std::uint32_t DailyUpdateEntry_crc32 = 0xF83B0570;

inline constexpr std::uintptr_t UseExitEntry_addr = 0x005B464C;
inline constexpr std::uint32_t UseExitEntry_len = 4;
inline constexpr std::uint32_t UseExitEntry_crc32 = 0x5809AA4E;

inline constexpr std::uintptr_t PocketLoadIcon_addr = 0x0026DB1C;
inline constexpr std::uint32_t PocketLoadIcon_len = 4;
inline constexpr std::uint32_t PocketLoadIcon_crc32 = 0xC31DF273;

inline constexpr std::uintptr_t PocketInit_addr = 0x002FCBB4;
inline constexpr std::uint32_t PocketInit_len = 4;
inline constexpr std::uint32_t PocketInit_crc32 = 0xF83B0570;

inline constexpr std::uintptr_t PocketEmpty_addr = 0x002FCB24;
inline constexpr std::uint32_t PocketEmpty_len = 4;
inline constexpr std::uint32_t PocketEmpty_crc32 = 0x76252507;

inline constexpr std::uintptr_t PocketFindEmpty_addr = 0x00723604;
inline constexpr std::uint32_t PocketFindEmpty_len = 4;
inline constexpr std::uint32_t PocketFindEmpty_crc32 = 0x2F862E7F;

inline constexpr std::uintptr_t PocketHidden_addr = 0x007238C0;
inline constexpr std::uint32_t PocketHidden_len = 4;
inline constexpr std::uint32_t PocketHidden_crc32 = 0x792D5167;

inline constexpr std::uintptr_t HiddenIconDtorEntry_addr = 0x002B99CC;
inline constexpr std::uint32_t HiddenIconDtorEntry_len = 4;
inline constexpr std::uint32_t HiddenIconDtorEntry_crc32 = 0x0FAD3324;

inline constexpr std::uintptr_t HiddenIconDeleteEntry_addr = 0x002B9974;
inline constexpr std::uint32_t HiddenIconDeleteEntry_len = 4;
inline constexpr std::uint32_t HiddenIconDeleteEntry_crc32 = 0x457B8C9C;

inline constexpr std::uintptr_t HiddenIconFind_addr = 0x00567E44;
inline constexpr std::uint32_t HiddenIconFind_len = 4;
inline constexpr std::uint32_t HiddenIconFind_crc32 = 0xC31DF273;

inline constexpr std::uintptr_t HiddenIconUpdate_addr = 0x004B9830;
inline constexpr std::uint32_t HiddenIconUpdate_len = 4;
inline constexpr std::uint32_t HiddenIconUpdate_crc32 = 0x2EF68993;

inline constexpr std::uintptr_t CameraHold0_addr = 0x001A5128;
inline constexpr std::uint32_t CameraHold0_len = 4;
inline constexpr std::uint32_t CameraHold0_crc32 = 0x89D974B2;

inline constexpr std::uintptr_t PanelCall0_addr = 0x001C513C;
inline constexpr std::uint32_t PanelCall0_len = 16;
inline constexpr std::uint32_t PanelCall0_crc32 = 0xD5667336;

inline constexpr std::uintptr_t PanelCall1_addr = 0x001C58F4;
inline constexpr std::uint32_t PanelCall1_len = 16;
inline constexpr std::uint32_t PanelCall1_crc32 = 0x83FD823C;

inline constexpr std::uintptr_t PanelCall2_addr = 0x001C5A34;
inline constexpr std::uint32_t PanelCall2_len = 16;
inline constexpr std::uint32_t PanelCall2_crc32 = 0x059B949B;

inline constexpr std::uintptr_t PanelCall3_addr = 0x001B0698;
inline constexpr std::uint32_t PanelCall3_len = 16;
inline constexpr std::uint32_t PanelCall3_crc32 = 0xED1141FD;

inline constexpr std::uintptr_t PanelCall4_addr = 0x001B0314;
inline constexpr std::uint32_t PanelCall4_len = 16;
inline constexpr std::uint32_t PanelCall4_crc32 = 0xC27345DF;

inline constexpr std::uintptr_t PanelCall5_addr = 0x001C58D0;
inline constexpr std::uint32_t PanelCall5_len = 16;
inline constexpr std::uint32_t PanelCall5_crc32 = 0x508BA27A;

inline constexpr std::uintptr_t PanelCall6_addr = 0x001B0288;
inline constexpr std::uint32_t PanelCall6_len = 16;
inline constexpr std::uint32_t PanelCall6_crc32 = 0xF5DA556E;

inline constexpr std::uintptr_t PanelCall7_addr = 0x00567A50;
inline constexpr std::uint32_t PanelCall7_len = 16;
inline constexpr std::uint32_t PanelCall7_crc32 = 0x2D0E18BA;

inline constexpr std::uintptr_t PanelCall8_addr = 0x00567DA4;
inline constexpr std::uint32_t PanelCall8_len = 16;
inline constexpr std::uint32_t PanelCall8_crc32 = 0xB6AB54D5;

inline constexpr std::uintptr_t PanelCall9_addr = 0x004BAD78;
inline constexpr std::uint32_t PanelCall9_len = 16;
inline constexpr std::uint32_t PanelCall9_crc32 = 0x2B61A4DA;

inline constexpr std::uintptr_t PanelCall10_addr = 0x00299F7C;
inline constexpr std::uint32_t PanelCall10_len = 16;
inline constexpr std::uint32_t PanelCall10_crc32 = 0xA3844A6A;

inline constexpr std::uintptr_t PanelCall11_addr = 0x002F6C28;
inline constexpr std::uint32_t PanelCall11_len = 16;
inline constexpr std::uint32_t PanelCall11_crc32 = 0x83A8CE44;

inline constexpr std::uintptr_t PanelCall12_addr = 0x002F72C4;
inline constexpr std::uint32_t PanelCall12_len = 16;
inline constexpr std::uint32_t PanelCall12_crc32 = 0x75D095FE;

inline constexpr std::uintptr_t InventoryIdle_addr = 0x0071C610;
inline constexpr std::uint32_t InventoryIdle_len = 4;
inline constexpr std::uint32_t InventoryIdle_crc32 = 0x0FAD3324;

inline constexpr std::uintptr_t InventorySelectedRow_addr = 0x007592E0;
inline constexpr std::uint32_t InventorySelectedRow_len = 4;
inline constexpr std::uint32_t InventorySelectedRow_crc32 = 0x9C43E081;

inline constexpr std::uintptr_t InventoryClearSelection_addr = 0x007592D4;
inline constexpr std::uint32_t InventoryClearSelection_len = 4;
inline constexpr std::uint32_t InventoryClearSelection_crc32 = 0x9C43E081;

inline constexpr std::uintptr_t InventoryChangeState_addr = 0x00815E8C;
inline constexpr std::uint32_t InventoryChangeState_len = 4;
inline constexpr std::uint32_t InventoryChangeState_crc32 = 0x2B0B52CD;

inline constexpr std::uintptr_t InventoryWaitInput_addr = 0x0019CB74;
inline constexpr std::uint32_t InventoryWaitInput_len = 4;
inline constexpr std::uint32_t InventoryWaitInput_crc32 = 0x25180375;

inline constexpr std::uintptr_t InventoryCategory_addr = 0x002FCB64;
inline constexpr std::uint32_t InventoryCategory_len = 4;
inline constexpr std::uint32_t InventoryCategory_crc32 = 0xF83B0570;

inline constexpr std::uintptr_t InventorySellPrice_addr = 0x00305688;
inline constexpr std::uint32_t InventorySellPrice_len = 4;
inline constexpr std::uint32_t InventorySellPrice_crc32 = 0x2F862E7F;

inline constexpr std::uintptr_t InventoryLoadIcon_addr = 0x0026DB1C;
inline constexpr std::uint32_t InventoryLoadIcon_len = 4;
inline constexpr std::uint32_t InventoryLoadIcon_crc32 = 0xC31DF273;

inline constexpr std::uintptr_t InventoryDrop_addr = 0x0019BFB0;
inline constexpr std::uint32_t InventoryDrop_len = 4;
inline constexpr std::uint32_t InventoryDrop_crc32 = 0x0C5F5924;

inline constexpr std::uintptr_t InventoryEat_addr = 0x0019C150;
inline constexpr std::uint32_t InventoryEat_len = 4;
inline constexpr std::uint32_t InventoryEat_crc32 = 0xBC997988;

inline constexpr std::uintptr_t ChatDeleteRange_addr = 0x005220D4;
inline constexpr std::uint32_t ChatDeleteRange_len = 16;
inline constexpr std::uint32_t ChatDeleteRange_crc32 = 0x7B367081;

inline constexpr std::uintptr_t ChatInsertChar_addr = 0x00521B28;
inline constexpr std::uint32_t ChatInsertChar_len = 16;
inline constexpr std::uint32_t ChatInsertChar_crc32 = 0x50C87277;

inline constexpr std::uintptr_t ChatFinishKey_addr = 0x005224B8;
inline constexpr std::uint32_t ChatFinishKey_len = 16;
inline constexpr std::uint32_t ChatFinishKey_crc32 = 0x0C1FAA6A;

inline constexpr std::uintptr_t ChatKanaKey_addr = 0x004F5654;
inline constexpr std::uint32_t ChatKanaKey_len = 4;
inline constexpr std::uint32_t ChatKanaKey_crc32 = 0xB6449D2D;

inline constexpr std::uintptr_t ChatKanaKeyAlt_addr = 0x004F56A4;
inline constexpr std::uint32_t ChatKanaKeyAlt_len = 4;
inline constexpr std::uint32_t ChatKanaKeyAlt_crc32 = 0x0CB9DA34;

inline constexpr std::uintptr_t ChatKanaMark_addr = 0x004F57A4;
inline constexpr std::uint32_t ChatKanaMark_len = 4;
inline constexpr std::uint32_t ChatKanaMark_crc32 = 0x6D8ED07F;

inline constexpr std::uintptr_t KeyboardAnimsDone_addr = 0x004FD9C8;
inline constexpr std::uint32_t KeyboardAnimsDone_len = 16;
inline constexpr std::uint32_t KeyboardAnimsDone_crc32 = 0x6D3BC7DB;

inline constexpr std::uintptr_t ChatSetCursor_addr = 0x00522020;
inline constexpr std::uint32_t ChatSetCursor_len = 16;
inline constexpr std::uint32_t ChatSetCursor_crc32 = 0x9ED7FDB8;

inline constexpr std::uintptr_t ChatFindPane_addr = 0x007461D0;
inline constexpr std::uint32_t ChatFindPane_len = 16;
inline constexpr std::uint32_t ChatFindPane_crc32 = 0x71E27DAC;

inline constexpr std::uintptr_t ChatSetText_addr = 0x00522638;
inline constexpr std::uint32_t ChatSetText_len = 4;
inline constexpr std::uint32_t ChatSetText_crc32 = 0x2F862E7F;

inline constexpr std::uintptr_t ChatDateRead_addr = 0x002FB3A4;
inline constexpr std::uint32_t ChatDateRead_len = 4;
inline constexpr std::uint32_t ChatDateRead_crc32 = 0x07FD5F3E;

inline constexpr std::uintptr_t ChatDateWrite_addr = 0x0056C5BC;
inline constexpr std::uint32_t ChatDateWrite_len = 4;
inline constexpr std::uint32_t ChatDateWrite_crc32 = 0xF83B0570;

inline constexpr std::uintptr_t ChatDateStore_addr = 0x0056A9C4;
inline constexpr std::uint32_t ChatDateStore_len = 4;
inline constexpr std::uint32_t ChatDateStore_crc32 = 0xF83B0570;

inline constexpr std::uintptr_t ChatMenuOpen_addr = 0x006D1330;
inline constexpr std::uint32_t ChatMenuOpen_len = 4;
inline constexpr std::uint32_t ChatMenuOpen_crc32 = 0xF83B0570;

inline constexpr std::uintptr_t ChatMenuIdle_addr = 0x006D1074;
inline constexpr std::uint32_t ChatMenuIdle_len = 4;
inline constexpr std::uint32_t ChatMenuIdle_crc32 = 0x28AD6757;

inline constexpr std::uintptr_t ChatNetFlag_addr = 0x00300914;
inline constexpr std::uint32_t ChatNetFlag_len = 4;
inline constexpr std::uint32_t ChatNetFlag_crc32 = 0x889FC869;

inline constexpr std::uintptr_t ChatRoomFlags_addr = 0x002F75E4;
inline constexpr std::uint32_t ChatRoomFlags_len = 4;
inline constexpr std::uint32_t ChatRoomFlags_crc32 = 0xC152E9FC;

inline constexpr std::uintptr_t ChatResetButtons_addr = 0x002F6E40;
inline constexpr std::uint32_t ChatResetButtons_len = 4;
inline constexpr std::uint32_t ChatResetButtons_crc32 = 0xC31DF273;

inline constexpr std::uintptr_t ClosetPageEntry_addr = 0x00267A50;
inline constexpr std::uint32_t ClosetPageEntry_len = 4;
inline constexpr std::uint32_t ClosetPageEntry_crc32 = 0x36B4982E;

inline constexpr std::uintptr_t ClosetCall0_addr = 0x001C3BCC;
inline constexpr std::uint32_t ClosetCall0_len = 4;
inline constexpr std::uint32_t ClosetCall0_crc32 = 0x2F862E7F;

inline constexpr std::uintptr_t ClosetCall1_addr = 0x001C3F54;
inline constexpr std::uint32_t ClosetCall1_len = 4;
inline constexpr std::uint32_t ClosetCall1_crc32 = 0x2B0B52CD;

inline constexpr std::uintptr_t ClosetCall2_addr = 0x001C38A0;
inline constexpr std::uint32_t ClosetCall2_len = 4;
inline constexpr std::uint32_t ClosetCall2_crc32 = 0xC31DF273;

inline constexpr std::uintptr_t ClosetCall3_addr = 0x001C3214;
inline constexpr std::uint32_t ClosetCall3_len = 4;
inline constexpr std::uint32_t ClosetCall3_crc32 = 0xF83B0570;

inline constexpr std::uintptr_t ClosetCall4_addr = 0x00297BDC;
inline constexpr std::uint32_t ClosetCall4_len = 4;
inline constexpr std::uint32_t ClosetCall4_crc32 = 0xF83B0570;

inline constexpr std::uintptr_t ClosetCall5_addr = 0x00297980;
inline constexpr std::uint32_t ClosetCall5_len = 4;
inline constexpr std::uint32_t ClosetCall5_crc32 = 0x2C02FA11;

inline constexpr std::uintptr_t ClosetCall6_addr = 0x00297BA0;
inline constexpr std::uint32_t ClosetCall6_len = 4;
inline constexpr std::uint32_t ClosetCall6_crc32 = 0xC31DF273;

inline constexpr std::uintptr_t ClosetCall7_addr = 0x00267660;
inline constexpr std::uint32_t ClosetCall7_len = 4;
inline constexpr std::uint32_t ClosetCall7_crc32 = 0x2E444448;

inline constexpr std::uintptr_t ClosetCall8_addr = 0x002B79C4;
inline constexpr std::uint32_t ClosetCall8_len = 4;
inline constexpr std::uint32_t ClosetCall8_crc32 = 0xF83B0570;

inline constexpr std::uintptr_t ClosetCall9_addr = 0x0026F030;
inline constexpr std::uint32_t ClosetCall9_len = 4;
inline constexpr std::uint32_t ClosetCall9_crc32 = 0x2F862E7F;

inline constexpr std::uintptr_t ClosetCall10_addr = 0x0026EC94;
inline constexpr std::uint32_t ClosetCall10_len = 4;
inline constexpr std::uint32_t ClosetCall10_crc32 = 0xF83B0570;

inline constexpr std::uintptr_t ClosetCall11_addr = 0x00568928;
inline constexpr std::uint32_t ClosetCall11_len = 4;
inline constexpr std::uint32_t ClosetCall11_crc32 = 0xF83B0570;

inline constexpr std::uintptr_t ClosetCall12_addr = 0x0071A288;
inline constexpr std::uint32_t ClosetCall12_len = 4;
inline constexpr std::uint32_t ClosetCall12_crc32 = 0x12759A3C;

inline constexpr std::uintptr_t ClosetCall13_addr = 0x0071A23C;
inline constexpr std::uint32_t ClosetCall13_len = 4;
inline constexpr std::uint32_t ClosetCall13_crc32 = 0x0EC5BE91;

inline constexpr std::uintptr_t ClosetCall14_addr = 0x00139FF4;
inline constexpr std::uint32_t ClosetCall14_len = 4;
inline constexpr std::uint32_t ClosetCall14_crc32 = 0x922B35A7;

inline constexpr std::uintptr_t ClosetCall15_addr = 0x005200B8;
inline constexpr std::uint32_t ClosetCall15_len = 4;
inline constexpr std::uint32_t ClosetCall15_crc32 = 0xF83B0570;

inline constexpr std::uintptr_t ClosetCall16_addr = 0x00567BAC;
inline constexpr std::uint32_t ClosetCall16_len = 4;
inline constexpr std::uint32_t ClosetCall16_crc32 = 0x2057ECCF;

inline constexpr std::uintptr_t ClosetCall17_addr = 0x002FB900;
inline constexpr std::uint32_t ClosetCall17_len = 4;
inline constexpr std::uint32_t ClosetCall17_crc32 = 0xF83B0570;

inline constexpr std::uintptr_t ClosetCall18_addr = 0x00693EE8;
inline constexpr std::uint32_t ClosetCall18_len = 4;
inline constexpr std::uint32_t ClosetCall18_crc32 = 0xC31DF273;

inline constexpr std::uintptr_t ClosetCall19_addr = 0x0081B41C;
inline constexpr std::uint32_t ClosetCall19_len = 4;
inline constexpr std::uint32_t ClosetCall19_crc32 = 0x2B0B52CD;

inline constexpr std::uintptr_t ClosetCall20_addr = 0x0058C7D4;
inline constexpr std::uint32_t ClosetCall20_len = 4;
inline constexpr std::uint32_t ClosetCall20_crc32 = 0x4468126B;

inline constexpr std::uintptr_t PocketTrashCall1_addr = 0x0022CA38;
inline constexpr std::uint32_t PocketTrashCall1_len = 4;
inline constexpr std::uint32_t PocketTrashCall1_crc32 = 0xF83B0570;

inline constexpr std::uintptr_t PocketTrashCall2_addr = 0x0022C88C;
inline constexpr std::uint32_t PocketTrashCall2_len = 4;
inline constexpr std::uint32_t PocketTrashCall2_crc32 = 0x5809AA4E;

inline constexpr std::uintptr_t PocketTrashCall3_addr = 0x0022C988;
inline constexpr std::uint32_t PocketTrashCall3_len = 4;
inline constexpr std::uint32_t PocketTrashCall3_crc32 = 0x2B0B52CD;

inline constexpr std::uintptr_t PocketTrashCall4_addr = 0x002D0660;
inline constexpr std::uint32_t PocketTrashCall4_len = 4;
inline constexpr std::uint32_t PocketTrashCall4_crc32 = 0xF83B0570;

inline constexpr std::uintptr_t PocketTrashCall5_addr = 0x002B6EC0;
inline constexpr std::uint32_t PocketTrashCall5_len = 4;
inline constexpr std::uint32_t PocketTrashCall5_crc32 = 0xA1333450;

inline constexpr std::uintptr_t PocketTrashCall6_addr = 0x0029BC24;
inline constexpr std::uint32_t PocketTrashCall6_len = 4;
inline constexpr std::uint32_t PocketTrashCall6_crc32 = 0xC31DF273;

inline constexpr std::uintptr_t PocketTrashCall7_addr = 0x0029B364;
inline constexpr std::uint32_t PocketTrashCall7_len = 4;
inline constexpr std::uint32_t PocketTrashCall7_crc32 = 0x2F862E7F;

inline constexpr std::uintptr_t PocketTrashCall8_addr = 0x0013F718;
inline constexpr std::uint32_t PocketTrashCall8_len = 4;
inline constexpr std::uint32_t PocketTrashCall8_crc32 = 0x2EF68993;

inline constexpr std::uintptr_t PocketTrashCall9_addr = 0x0013F84C;
inline constexpr std::uint32_t PocketTrashCall9_len = 4;
inline constexpr std::uint32_t PocketTrashCall9_crc32 = 0x64871CBF;

inline constexpr std::uintptr_t PocketTrashCall10_addr = 0x0073B43C;
inline constexpr std::uint32_t PocketTrashCall10_len = 4;
inline constexpr std::uint32_t PocketTrashCall10_crc32 = 0x6137D50B;

inline constexpr std::uintptr_t PocketTrashCall11_addr = 0x00148CB0;
inline constexpr std::uint32_t PocketTrashCall11_len = 4;
inline constexpr std::uint32_t PocketTrashCall11_crc32 = 0xA7E3F07A;

inline constexpr std::uintptr_t RoomCameraCall0_addr = 0x001A3160;
inline constexpr std::uint32_t RoomCameraCall0_len = 4;
inline constexpr std::uint32_t RoomCameraCall0_crc32 = 0xC31DF273;

inline constexpr std::uintptr_t RoomCameraCall1_addr = 0x001A4DB8;
inline constexpr std::uint32_t RoomCameraCall1_len = 4;
inline constexpr std::uint32_t RoomCameraCall1_crc32 = 0xC31DF273;

inline constexpr std::uintptr_t RoomCameraCall2_addr = 0x006E158C;
inline constexpr std::uint32_t RoomCameraCall2_len = 4;
inline constexpr std::uint32_t RoomCameraCall2_crc32 = 0x94B96B19;

inline constexpr std::uintptr_t RoomCameraCall3_addr = 0x0047D2C4;
inline constexpr std::uint32_t RoomCameraCall3_len = 4;
inline constexpr std::uint32_t RoomCameraCall3_crc32 = 0xAD63F9C9;

inline constexpr std::uintptr_t RoomCameraCall4_addr = 0x0047D28C;
inline constexpr std::uint32_t RoomCameraCall4_len = 4;
inline constexpr std::uint32_t RoomCameraCall4_crc32 = 0xAD63F9C9;

inline constexpr std::uintptr_t RoomCameraCall5_addr = 0x005CDAE4;
inline constexpr std::uint32_t RoomCameraCall5_len = 4;
inline constexpr std::uint32_t RoomCameraCall5_crc32 = 0x28AD6757;

inline constexpr std::uintptr_t RoomTrashCall0_addr = 0x004E8650;
inline constexpr std::uint32_t RoomTrashCall0_len = 4;
inline constexpr std::uint32_t RoomTrashCall0_crc32 = 0xC31DF273;

inline constexpr std::uintptr_t RoomTrashCall1_addr = 0x0056FD10;
inline constexpr std::uint32_t RoomTrashCall1_len = 4;
inline constexpr std::uint32_t RoomTrashCall1_crc32 = 0xC31DF273;

inline constexpr std::uintptr_t RoomPlaceCall0_addr = 0x006920CC;
inline constexpr std::uint32_t RoomPlaceCall0_len = 4;
inline constexpr std::uint32_t RoomPlaceCall0_crc32 = 0x7D7B1323;

inline constexpr std::uintptr_t RoomPlaceCall1_addr = 0x0068FA84;
inline constexpr std::uint32_t RoomPlaceCall1_len = 4;
inline constexpr std::uint32_t RoomPlaceCall1_crc32 = 0xEBF06CA7;

inline constexpr std::uintptr_t RoomPlaceCall2_addr = 0x00317090;
inline constexpr std::uint32_t RoomPlaceCall2_len = 4;
inline constexpr std::uint32_t RoomPlaceCall2_crc32 = 0x2F862E7F;

inline constexpr std::uintptr_t RoomPlaceCall3_addr = 0x002853A8;
inline constexpr std::uint32_t RoomPlaceCall3_len = 4;
inline constexpr std::uint32_t RoomPlaceCall3_crc32 = 0x2E444448;

inline constexpr std::uintptr_t RoomPlaceCall4_addr = 0x004E9314;
inline constexpr std::uint32_t RoomPlaceCall4_len = 4;
inline constexpr std::uint32_t RoomPlaceCall4_crc32 = 0x07FD5F3E;

inline constexpr std::uintptr_t RoomPlaceCall5_addr = 0x007449D4;
inline constexpr std::uint32_t RoomPlaceCall5_len = 4;
inline constexpr std::uint32_t RoomPlaceCall5_crc32 = 0xC31DF273;

inline constexpr std::uintptr_t RoomPlaceCall6_addr = 0x00751220;
inline constexpr std::uint32_t RoomPlaceCall6_len = 4;
inline constexpr std::uint32_t RoomPlaceCall6_crc32 = 0x2C02FA11;

inline constexpr std::uintptr_t RoomPlaceCall7_addr = 0x002C5FA8;
inline constexpr std::uint32_t RoomPlaceCall7_len = 4;
inline constexpr std::uint32_t RoomPlaceCall7_crc32 = 0xC31DF273;

inline constexpr std::uintptr_t RoomPlaceCall8_addr = 0x002C6CCC;
inline constexpr std::uint32_t RoomPlaceCall8_len = 4;
inline constexpr std::uint32_t RoomPlaceCall8_crc32 = 0xC31DF273;

inline constexpr std::uintptr_t RoomPlaceCall9_addr = 0x002D52D4;
inline constexpr std::uint32_t RoomPlaceCall9_len = 4;
inline constexpr std::uint32_t RoomPlaceCall9_crc32 = 0xF7D0F5EC;

inline constexpr std::uintptr_t RoomPlaceCall10_addr = 0x002D5728;
inline constexpr std::uint32_t RoomPlaceCall10_len = 4;
inline constexpr std::uint32_t RoomPlaceCall10_crc32 = 0xF7D0F5EC;

inline constexpr std::uintptr_t RoomPlaceCall11_addr = 0x006F9728;
inline constexpr std::uint32_t RoomPlaceCall11_len = 4;
inline constexpr std::uint32_t RoomPlaceCall11_crc32 = 0xF83B0570;

inline constexpr std::uintptr_t RoomPlaceCall12_addr = 0x006F8F24;
inline constexpr std::uint32_t RoomPlaceCall12_len = 4;
inline constexpr std::uint32_t RoomPlaceCall12_crc32 = 0xC31DF273;

inline constexpr std::uintptr_t RoomPlaceCall13_addr = 0x005B3438;
inline constexpr std::uint32_t RoomPlaceCall13_len = 4;
inline constexpr std::uint32_t RoomPlaceCall13_crc32 = 0xD849D8BD;

inline constexpr std::uintptr_t RoomPlaceCall14_addr = 0x002FF92C;
inline constexpr std::uint32_t RoomPlaceCall14_len = 4;
inline constexpr std::uint32_t RoomPlaceCall14_crc32 = 0x2D9EA6DD;

inline constexpr std::uintptr_t RoomPlaceCall15_addr = 0x004F05F4;
inline constexpr std::uint32_t RoomPlaceCall15_len = 4;
inline constexpr std::uint32_t RoomPlaceCall15_crc32 = 0xC31DF273;

inline constexpr std::uintptr_t RoomPlaceCall16_addr = 0x004A90FC;
inline constexpr std::uint32_t RoomPlaceCall16_len = 4;
inline constexpr std::uint32_t RoomPlaceCall16_crc32 = 0xEBF06CA7;

inline constexpr std::uintptr_t RoomInteriorCall0_addr = 0x004E8880;
inline constexpr std::uint32_t RoomInteriorCall0_len = 4;
inline constexpr std::uint32_t RoomInteriorCall0_crc32 = 0xC31DF273;

inline constexpr std::uintptr_t RoomInteriorCall1_addr = 0x00744BDC;
inline constexpr std::uint32_t RoomInteriorCall1_len = 4;
inline constexpr std::uint32_t RoomInteriorCall1_crc32 = 0x701C0CF4;

inline constexpr std::uintptr_t RoomInteriorCall2_addr = 0x00744BFC;
inline constexpr std::uint32_t RoomInteriorCall2_len = 4;
inline constexpr std::uint32_t RoomInteriorCall2_crc32 = 0x5CDFD558;

inline constexpr std::uintptr_t RoomInteriorCall3_addr = 0x00747B34;
inline constexpr std::uint32_t RoomInteriorCall3_len = 4;
inline constexpr std::uint32_t RoomInteriorCall3_crc32 = 0x98B93C0E;

inline constexpr std::uintptr_t RoomInteriorCall4_addr = 0x0074798C;
inline constexpr std::uint32_t RoomInteriorCall4_len = 4;
inline constexpr std::uint32_t RoomInteriorCall4_crc32 = 0x849F9F7E;

inline constexpr std::uintptr_t RoomInteriorCall5_addr = 0x00768448;
inline constexpr std::uint32_t RoomInteriorCall5_len = 4;
inline constexpr std::uint32_t RoomInteriorCall5_crc32 = 0xF83B0570;

inline constexpr std::uintptr_t RoomInteriorCall6_addr = 0x0076A390;
inline constexpr std::uint32_t RoomInteriorCall6_len = 4;
inline constexpr std::uint32_t RoomInteriorCall6_crc32 = 0xF83B0570;

inline constexpr std::uintptr_t RoomInteriorCall7_addr = 0x005CD50C;
inline constexpr std::uint32_t RoomInteriorCall7_len = 4;
inline constexpr std::uint32_t RoomInteriorCall7_crc32 = 0xF83B0570;

inline constexpr std::uintptr_t RoomInteriorCall8_addr = 0x005B371C;
inline constexpr std::uint32_t RoomInteriorCall8_len = 4;
inline constexpr std::uint32_t RoomInteriorCall8_crc32 = 0xD849D8BD;

inline constexpr std::uintptr_t RoomInteriorCall9_addr = 0x006A53DC;
inline constexpr std::uint32_t RoomInteriorCall9_len = 4;
inline constexpr std::uint32_t RoomInteriorCall9_crc32 = 0x889FC869;

inline constexpr std::uintptr_t RoomInteriorCall10_addr = 0x0056FD10;
inline constexpr std::uint32_t RoomInteriorCall10_len = 4;
inline constexpr std::uint32_t RoomInteriorCall10_crc32 = 0xC31DF273;

inline constexpr std::uintptr_t RoomCopyCall0_addr = 0x00750A38;
inline constexpr std::uint32_t RoomCopyCall0_len = 4;
inline constexpr std::uint32_t RoomCopyCall0_crc32 = 0x25180375;

inline constexpr std::uintptr_t RoomCopyCall1_addr = 0x004E8650;
inline constexpr std::uint32_t RoomCopyCall1_len = 4;
inline constexpr std::uint32_t RoomCopyCall1_crc32 = 0xC31DF273;

inline constexpr std::uintptr_t PlayerCloneCall0_addr = 0x001CF0D8;
inline constexpr std::uint32_t PlayerCloneCall0_len = 4;
inline constexpr std::uint32_t PlayerCloneCall0_crc32 = 0x2C02FA11;

inline constexpr std::uintptr_t PlayerCloneCall1_addr = 0x001D2CCC;
inline constexpr std::uint32_t PlayerCloneCall1_len = 4;
inline constexpr std::uint32_t PlayerCloneCall1_crc32 = 0x8E0D96D7;

inline constexpr std::uintptr_t PlayerCloneCall2_addr = 0x002138FC;
inline constexpr std::uint32_t PlayerCloneCall2_len = 4;
inline constexpr std::uint32_t PlayerCloneCall2_crc32 = 0xC31DF273;

inline constexpr std::uintptr_t PlayerCloneCall3_addr = 0x0049AE18;
inline constexpr std::uint32_t PlayerCloneCall3_len = 4;
inline constexpr std::uint32_t PlayerCloneCall3_crc32 = 0x2893278E;

} // namespace gohan::game::generated
