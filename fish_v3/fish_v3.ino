// Fish Tank 魚缸
// Copyright (c) 2026 LemonT06
// 電子魚缸這個想法不是我原創的；魚缸裡的所有內容（魚、動畫、互動）都是我自己做的。
// SPDX-License-Identifier: CC-BY-NC-4.0
// 可以分享和修改，但要標明作者，不可商用：https://creativecommons.org/licenses/by-nc/4.0/
// 使用的函式庫依各自的授權條款。
//
// 燒錄前請選：工具 > Partition Scheme > Custom，會用同資料夾的 partitions.csv（兩個約 2 MB 的程式區，無線更新需要兩個）
#include <LovyanGFX.hpp>
#include <Preferences.h>
#include <WiFi.h>
#include <esp_wifi.h>
#include <esp_ota_ops.h>
#include <esp_partition.h>
#include <WiFiManager.h>   // 函式庫：WiFiManager by tzapu
#include <time.h>
#include <math.h>

// Arduino 預設 -Os（省空間）；本檔改用 -O2，ESP32-C3 沒有 FPU，內迴圈差異明顯
#pragma GCC optimize("O2")

// ================= 效能設定 =================
#define LCD_SPI_HZ      40000000UL // 實際頻率 = 80MHz / 整數；原本寫 32MHz 其實只跑 26.7MHz。若出現雜點請改回 32000000UL
#define FRAME_MIN_MS    25         // 最短影格時間（25ms = 上限 40 FPS），多餘時間讓 CPU 休息降溫
#define SHOW_PERF_LOG   false      // true = 每 2 秒從序列埠印出 FPS / 每張耗時 / 傳送比例

// ================= 基礎與你的 24.5mm 透鏡專屬校準設定 =================
#define SCREEN_W 240
#define SCREEN_H 240

#define SCREEN_ROTATION 4
const int   VIEW_X0         = 15;
const int   VIEW_X1         = 233;
const int   VIEW_Y0         = 7;
const int   VIEW_Y1         = 223;
const int   VIEW_W          = (VIEW_X1 - VIEW_X0 + 1); // 219
const int   VIEW_H          = (VIEW_Y1 - VIEW_Y0 + 1); // 217
const float WATER_SURFACE_Y = 35.0f;

// ★速度開關（true = 快速驗收模式；false = 正式 5~7 天魚 / 7~9 天神龍養成模式）
#define DEMO_FAST_MODE false

// 控制腳位（維持你原本接好的 0/1/2 觸控＋內建 BOOT 鍵）
#define BTN_PIN   9
#define BLK_PIN   10
#define TOUCH_GND 0
#define TOUCH_VCC 1
#define TOUCH_PIN 2

// ================= 生態時間與常數 =================
const float LIFE_MIN_SEC        = DEMO_FAST_MODE ? 140.0f : (5.0f * 86400.0f);
const float LIFE_MAX_SEC        = DEMO_FAST_MODE ? 180.0f : (7.0f * 86400.0f);
const float DRAGON_LIFE_MIN_SEC = DEMO_FAST_MODE ? 195.0f : (7.0f * 86400.0f);
const float DRAGON_LIFE_MAX_SEC = DEMO_FAST_MODE ? 240.0f : (9.0f * 86400.0f);
const float CRAB_LIFE_MIN_SEC   = DEMO_FAST_MODE ? 210.0f : (8.0f * 86400.0f);
const float CRAB_LIFE_MAX_SEC   = DEMO_FAST_MODE ? 260.0f : (11.0f * 86400.0f);
const float EGG_HATCH_SEC       = DEMO_FAST_MODE ? 7.0f   : (1.0f * 3600.0f);
const float STAR_SWAP_SEC       = DEMO_FAST_MODE ? 3.5f   : 1800.0f;      // 星空龍蛋裝成普通蛋多久；換好之後才開始算孵化時間
const float STARTER_HATCH_SEC   = DEMO_FAST_MODE ? 3.0f   : 15.0f;
const float MATE_COOLDOWN_SEC   = DEMO_FAST_MODE ? 16.0f  : (0.8f * 86400.0f);
const float FEED_AGE_BOOST      = DEMO_FAST_MODE ? 6.5f   : (1.5f * 3600.0f);
const float FEED_MATE_BOOST     = DEMO_FAST_MODE ? 8.0f   : (3.0f * 3600.0f);

const float GRASS_GROW_PER_SEC = DEMO_FAST_MODE ? 0.55f : (24.0f / 86400.0f);
const float CRAB_SLEEP_GAP_MIN = DEMO_FAST_MODE ? 45.0f : (4.0f * 3600.0f);   // 螃蟹每 4～5 小時回窩睡一次
const float CRAB_SLEEP_GAP_MAX = DEMO_FAST_MODE ? 60.0f : (5.0f * 3600.0f);
const float CRAB_SLEEP_SEC     = DEMO_FAST_MODE ? 12.0f : (20.0f * 60.0f);    // 一次睡多久
const float CRAB_TRIM_CD_SEC   = DEMO_FAST_MODE ? 14.0f : 900.0f;

const float FOOD_FULLNESS_GAIN = 32.0f;
const float FULL_THRESHOLD     = 85.0f;
const float HUNGRY_THRESHOLD   = 28.0f;
const float DIGEST_PER_SEC     = DEMO_FAST_MODE ? 0.95f : (100.0f / (6.0f * 3600.0f));

const float AWAKE_MIN_SEC = DEMO_FAST_MODE ? 14.0f : (50.0f * 60.0f);
const float AWAKE_MAX_SEC = DEMO_FAST_MODE ? 26.0f : (75.0f * 60.0f);
const float SLEEP_MIN_SEC = DEMO_FAST_MODE ? 6.0f  : 30.0f;
const float SLEEP_MAX_SEC = DEMO_FAST_MODE ? 10.0f : 60.0f;
// 剛發生這些事之後多久都不會睡（晚上也一樣）
const float NOSLEEP_SCARED_SEC = DEMO_FAST_MODE ? 14.0f : (12.0f * 60.0f);   // 睡到一半被吵醒
const float NOSLEEP_MATED_SEC  = DEMO_FAST_MODE ? 14.0f : (15.0f * 60.0f);   // 交配、產卵
const float NOSLEEP_BORN_SEC   = DEMO_FAST_MODE ? 18.0f : (30.0f * 60.0f);   // 剛出生
const float NOSLEEP_ACTIVE_SEC = DEMO_FAST_MODE ? 8.0f  : (5.0f * 60.0f);    // 吃東西、跨年慶祝、送別神龍

// ★四季節日頭飾與跨年煙花測試開關（正式使用請維持 SKIN_NONE 與 false）
struct BdBox;
const uint8_t BDAYS[][2] = {{7, 9}, {10, 18}};              // 生日（月、日）：當天 0 點出現禮物
enum HolidaySkin : uint8_t {
  SKIN_NONE = 0,
  SKIN_XMAS,
  SKIN_NEWYEAR,
  SKIN_CNY,
  SKIN_SPRING,
  SKIN_SUMMER,
  SKIN_MIDAUTUMN,
  SKIN_HALLOWEEN,
  SKIN_LANTERN,      // 元宵節
  SKIN_DRAGONBOAT,   // 端午節
  SKIN_EASTER,  // 復活節
  SKIN_BDAY,                                               // 生日帽，只有魚在用
  SKIN_HORN                                                // 小龍角：躍過龍門的魚
};
#define FORCE_HOLIDAY_TEST SKIN_NONE
#define FORCE_NYE_TEST     false

enum Species : uint8_t {
  SP_CLOWN     = 0,
  SP_TETRA     = 1,
  SP_BUTTERFLY = 2,
  SP_SAKURA    = 3, // ★1階：櫻花半月鬥魚（16星旋轉星環）
  SP_BETTA     = 4, // ★★2階：粉藍漸層泰國鬥魚（16星粉藍星環＋短拉絲飄雲）
  SP_RETIRED   = 5, // 極光神仙魚已經拿掉；編號留著不用，舊存檔的 6、7 號才不會錯位
  SP_ICE       = 6, // 聖誕限定：冰晶藍魚（星環＋雪花＋寒雲，偶爾凍住前面的魚）
  SP_DRAGON    = 7, // ★★★★★神話：寶石神龍（金／白／紅／藍）
  SP_SKELETON   = 8, // 萬聖節：骷髏魚
  SP_FORTUNE    = 9, // 新年：財神魚
  SP_RABBIT     = 10, // 中秋：玉兔魚
  SP_DRAGONBOAT = 11, // 端午：龍舟魚
  SP_EGGFISH    = 12, // 復活節：彩蛋魚
  SP_SKYLAMP    = 13, // 元宵：孔明燈魚
  SP_KOI        = 14, // 春天：櫻花錦鯉
  SP_FIREFLY    = 15, // 夏天：螢火蟲魚
  SP_MAPLE      = 16, // 秋天：楓葉魚
  SP_SNOW       = 17, // 冬天：雪花魚
  SP_SANTA      = 18, // 聖誕：聖誕老人魚
  SP_NIAN       = 19, // 新年：年獸魚
  SP_SHARK      = 20, // 鯊魚嘉賓：不會存檔，只是路過
  SP_LAST_SAVED = SP_NIAN // 存檔裡最大的編號
};

enum CrabMode : uint8_t {
  CRAB_WALK = 0,
  CRAB_WAVE = 1,
  CRAB_HIDE = 2,
  CRAB_TRIM = 3,
  CRAB_SEEK_FISH = 4,
  CRAB_HAUL_FISH = 5,
  CRAB_ENTER = 6,
  CRAB_HAUL_CRAB = 7,
  CRAB_FETCH_EGGS = 8,   // 走到石洞門口，準備進去拿蛋
  CRAB_DELIVER_EGGS = 9, // 抱著兩顆蛋從石洞出來
  CRAB_GO_HOME = 10,     // 以下五種都在石洞裡：回窩、休息、睡覺、被嚇到、出門
  CRAB_HOME_REST = 11,
  CRAB_HOME_SLEEP = 12,
  CRAB_STARTLED = 13,
  CRAB_LEAVE_HOME = 14,
  CRAB_FIND_EGGS = 15,   // 半個身體走進石洞，準備掏蛋
  CRAB_RIDE = 16         // 被神龍載走（細節看 crabRide）
};
const float CRAB_HOME_X = VIEW_X1 - 57.0f;      // 螃蟹在石洞裡休息的位置（石洞在右邊，洞口朝左）
const float CRAB_DOOR_X = VIEW_X1 - 81.0f;      // 洞口外面：從這裡走進洞、也從這裡出來

const int MAX_FISH      = 7;                    // 存檔的格子數，改了舊存檔會讀不到
const int MAX_POP       = 5;                    // 普通魚＋季節魚（含蛋）最多幾條；節日魚另外算，最多再加 1 條（太多會掉幀）
const int MAX_EGGS      = 5;
const int NUM_BLADES    = 11;
const int MAX_FOOD      = 14;
const int NUM_BUBBLES   = 8;
const int MAX_HEARTS    = 10;
const int MAX_RIPPLES   = 6;
const int MAX_SPARKLES  = 28;
const int MAX_CLOUDS    = 20;
const int MAX_ZZZ       = 8;
const int MAX_ANGRY     = 8;
const int MAX_TRIMLEAF  = 10;
const int MAX_FW_ROCKETS = 3;
const int MAX_FW_SPARKS  = 64;

const int FISH_W = 28, FISH_H = 18;
const int CRAB_W = 18, CRAB_H = 12;

const uint32_t SAVE_MAGIC = 0xF154E012;

// ================= 所有資料結構（必須放在所有函式之前） =================
struct RGB { uint8_t r, g, b; };

struct Fish {
  bool active, isFemale, dying, sleeping, corpse;
  uint8_t species, variant;
  float dyingProgress;
  float age, maxAge, mateCooldown, fullness;
  float sleepTimer, zzzCooldown;
  float angryTimer, noSleep;           // noSleep：還有幾秒不會睡覺
  uint16_t generation;
  RGB body, stripe, fin;
  float x, y, vx, baseY;
  float targetVx, turnScale; // 平滑轉身：目標水平速度與側身縮放(-1..+1)
  float roamTimer, climb;    // 隨機游泳：這一段還剩幾秒、上升下降有多快
  float spine[8];            // 從頭(0)到尾(7)每一節的朝向：頭帶路，後面每一節走頭走過的路
  float bobAmp, bobSpeed, phase, tailPhase;
  bool  turnBack = false, turnRoll = false;   // 這次轉身是背對我們轉過去嗎、下次的方向抽好了沒
  float vy, pitch, effort, depthGoal; // 垂直速度、抬頭低頭的斜度、擺尾力道(0~1)、想游去的深度
};

// 魚頭的姿勢，給帽子、墨鏡這些裝飾品用。sn/cs：頭轉到哪個方向（sn=±1 側面，cs=1 正面）；tilt：抬頭低頭
struct FishHead {
  float x, y, eyeX, eyeY, eyeHalf;
  float sn, cs, tilt;
};

struct Crab {
  bool active, dying, corpse;
  uint8_t mode;
  int targetBlade;
  float dyingProgress;
  float age, maxAge;
  float x, vx;
  float stateTimer, trimCooldown, bubbleCooldown;
  float animPhase, respawnTimer;
};

struct TankJelly {
  float x, y, vx, vy, pulsePhase;
  float drift, wander; // 實際橫向速度（慢慢轉向）、想待的深度變化
};

struct Egg {
  bool active, isFemale;
  uint8_t species, variant;
  uint16_t generation;
  float x, y, targetY, timer, hatchTime;
  RGB body, stripe, fin;
};

struct MatingEvent {
  bool active;
  int maleIdx, femaleIdx, phase;
  float timer, cx, cy, angle;
};

struct GrassBlade {
  float baseX, height, minHeight, maxHeight, trimHeight;
  float baseWidth, lean, swayAmp, phase, grabBend;
  uint8_t style;
  bool isBackLayer;
  uint16_t colDark, colMain, colLight;
};

struct Rift { float x, y, h, w, open; };                 // 星空龍的宇宙裂縫
extern float iceHold[], hitT[]; void drawTankFishOne(int i, float t);
struct Food       { bool active, enteredWater; float x, y, vy, phase; };
struct Bubble     { float x, y, speed, radius, phase; bool isSpirit; };
struct Heart      { bool active; float x, y, vy; float life; };
struct Ripple     { bool active; float x, radius, maxRadius; };
struct Sparkle    { bool active, isSnow; float x, y, vx, vy; float life, maxLife; RGB col; uint8_t size; };
struct WispyCloud { bool active, flip; float x, y, vx, vy; float life, maxLife; RGB shade, body, top; };
struct Zzz        { bool active; float x, y, vx, vy; float life, maxLife; uint8_t sz; };
struct AngryMark  { bool active; float x, y, vy; float life, maxLife; };
struct TrimLeaf   { bool active; float x, y, vx, vy; float life, maxLife; uint16_t col; };

struct LimP { bool on; uint8_t k; float x, y, q, fx; };
const int MAX_LIMP = 12;
struct LimFx { int idx; uint8_t k; float next, a, wait, dir; LimP p[MAX_LIMP]; };   // 哪條魚、下一個粒子、動作做到哪（0 = 沒在做，做完是 1）、還有幾秒做下一次、朝哪邊

struct FwRocket   { bool active; float x, y, vx, vy, targetY; RGB col; };
struct FwSpark    { bool active; float x, y, vx, vy; float life, maxLife; RGB col; };
struct NyeGlyph { const uint8_t *rows; uint8_t cols, numRows; float x, y, s; RGB top, bot; };

struct FishSave {
  uint8_t active, isFemale, dying, species, variant;
  uint16_t generation;
  float age, maxAge, mateCooldown, fullness;
  RGB body, stripe, fin;
};
struct EggSave {
  uint8_t active, isFemale, species, variant;
  uint16_t generation;
  float x, y, targetY, timer, hatchTime;
  RGB body, stripe, fin;
};
struct CrabSave {
  uint8_t active, dying;
  float age, maxAge, x;
};
struct SaveState {
  uint32_t magic;
  FishSave fishes[MAX_FISH];
  EggSave  eggs[MAX_EGGS];
  CrabSave crab;
};
// ================= 整數小數：這顆晶片沒有浮點硬體，繪圖改用 16.16 定點數算，畫面一樣但快很多 =================
int32_t q16Bits(uint32_t b);                             // 小數轉定點
struct q16 {
  int32_t v;
  q16() = default;
  __attribute__((always_inline)) constexpr q16(int i) : v(i * 65536) {}
  __attribute__((always_inline)) constexpr q16(float f) : v(__builtin_constant_p(f) ? (int32_t)(f * 65536.0f) : q16Bits(__builtin_bit_cast(uint32_t, f))) {}
  __attribute__((always_inline)) constexpr q16(double d) : v((int32_t)(d * 65536.0)) {}
  __attribute__((always_inline)) static constexpr q16 raw(int32_t r) { q16 a(0); a.v = r; return a; }
  template <class T> __attribute__((always_inline)) explicit constexpr operator T() const { return (T)((v + ((v >> 31) & 0xFFFF)) >> 16); }   // 和 (int)float 一樣往 0 捨去
  __attribute__((always_inline)) float f() const { return v * (1.0f / 65536.0f); }
  __attribute__((always_inline)) q16 operator-() const { return raw(-v); }
  __attribute__((always_inline)) q16 &operator+=(q16 b) { v += b.v; return *this; }
  __attribute__((always_inline)) q16 &operator-=(q16 b) { v -= b.v; return *this; }
  __attribute__((always_inline)) q16 &operator*=(q16 b) { v = (int32_t)(((int64_t)v * b.v) >> 16); return *this; }
  __attribute__((always_inline)) q16 &operator/=(q16 b) { *this = *this / b; return *this; }
  __attribute__((always_inline)) friend constexpr q16 operator+(q16 a, q16 b) { return raw(a.v + b.v); }
  __attribute__((always_inline)) friend constexpr q16 operator-(q16 a, q16 b) { return raw(a.v - b.v); }
  __attribute__((always_inline)) friend constexpr q16 operator*(q16 a, q16 b) { return raw((int32_t)(((int64_t)a.v * b.v) >> 16)); }
  friend q16 operator/(q16 a, q16 b);
  __attribute__((always_inline)) friend constexpr bool operator<(q16 a, q16 b)  { return a.v < b.v; }
  __attribute__((always_inline)) friend constexpr bool operator>(q16 a, q16 b)  { return a.v > b.v; }
  __attribute__((always_inline)) friend constexpr bool operator<=(q16 a, q16 b) { return a.v <= b.v; }
  __attribute__((always_inline)) friend constexpr bool operator>=(q16 a, q16 b) { return a.v >= b.v; }
  __attribute__((always_inline)) friend constexpr bool operator==(q16 a, q16 b) { return a.v == b.v; }
};

struct NetPose    { float hx, hy, cx, cy, ang, rx, ry, axis, bagX, bagY; };
// ================= 7 套精修寶石像素魚貼圖 (28x18) =================
const char* const FISH_SPRITES[7][FISH_H] = {
  // 0: 圓滾滾小丑魚
  {
    "............................",
    "............tttt............",
    "..........ttfffftt..........",
    "..ttt....tffddddfft.........",
    ".tffft..dddhhbbbddd.........",
    ".tfffftddbhbsbbbsbdd........",
    "..fffftdbbbbsbbbbsbbbd......",
    "..fffffbbbbbsbbbbsbwkbd.....",
    "...ffffbbbbbsbbbbsbkkbbd....",
    "...ffffbbbbbsbbbbsbbllbd....",
    "..ffffflbbbbsbbbbsbblbb.....",
    "..fffft.lllbbbsbbbslll......",
    ".tffft....tffflbllll........",
    ".tfft......tffft............",
    "..tt........ttt.............",
    "............................",
    "............................",
    "............................"
  },
  // 1: 紅蓮霓虹燈魚
  {
    "............................",
    "............................",
    "............................",
    ".tt..........ttt............",
    ".tft........tffft...........",
    "..fft.....ddhhsssddd........",
    "..ffft..ddssssssssssdd......",
    "...ffffdbbbbbbbsssbbwkbd....",
    "...ffffbffffffbbbbbbkkbbd...",
    "...ffffbfffffffbbbbbbblbd...",
    "..fffftllfffffflllllllbb....",
    "..ffft....tffftll...........",
    ".tft.......ttt..............",
    ".tt.........................",
    "............................",
    "............................",
    "............................",
    "............................"
  },
  // 2: 熱帶蝶魚
  {
    "............................",
    "..........tttttt............",
    "........ttfffffftt..........",
    ".......tfffddddffft.........",
    ".tt...tffddhhbbbdddd........",
    ".tft..tffdbbaabbbsbdd.......",
    "..ffttffbbbbaabbbsbbdd......",
    "..ffffffbbbbbbbbbsbwkbd.....",
    "...fffffbbbbbbbbbsbkkbbbd...",
    "...fffffbbbbbbbbbsbbbbbbbd..",
    "..fffffflbbbbbbbbsbbllllb...",
    "..ffttffllbbbbbbbsbllll.....",
    ".tft..tffllbbbbbbllll.......",
    ".tt....tffllllbllll.........",
    "........tfffffffft..........",
    ".........tttttttt...........",
    "............................",
    "............................"
  },
  // 3: ★1階稀有・櫻花半月鬥魚（Sakura）
  {
    "....ttttt.....ttttt.........",
    "..ttftffft..ttftffft........",
    ".tffftfffft.tffftffft.......",
    ".tffftfffft..tffddddt.......",
    "tffftffffff..ddhhbbddd......",
    "tffftffffff.dbhbbsbbbbd.....",
    "tffftffffffdbbbbsbbbwkbd....",
    ".tffftfffffbbbbbsbbbkkbbd...",
    "tffftffffffbbbbbsbbbbbbd....",
    "tffftffffff.llbbsbblllb.....",
    "tffftffffff..tffftffft......",
    ".tffftfffft.tffftfffft......",
    ".tffftfffft..tffftffft......",
    "..ttftffft....ttftfft.......",
    "....ttttt.......tttt........",
    "............................",
    "............................",
    "............................"
  },
  // 4: ★★2階史詩・粉藍漸層超長飄逸鰭泰國鬥魚
  {
    "......ttttt.................",
    "....ttffftfftt..............",
    "...tfffaaaaffft.............",
    ".tffffffaaaasaft............",
    "tfffffffaaaassaft...........",
    "tfffaftfaassddhhbbddd.......",
    ".tfffaaaassdbhbbsbbbbdd.....",
    "..tfffaaaasdbbbbsbbbwkbd....",
    ".tffffaaaasbbbbbsbbbkkbbd...",
    "tfffffaaaasbbbbbsbbbbbbbd...",
    "tfffaaaasssllbbsbbllllb.....",
    ".tfffaaaasffffaasssat.......",
    "..tfffaaaffffffaaasaft......",
    ".tffftfffffffffaaaaft.......",
    "tffft..tt.ttffffaaaft.......",
    ".ttt.....tffffffftft........",
    "..........tttttttt..........",
    "............................"
  },
  {},   // 5：已經拿掉的編號，不會用到
  // 6: ★★★★最稀有・冰晶藍魚
  {
    "...............t............",
    ".............t.ft...........",
    ".t..........tffftt..........",
    ".tf.........tfffftt.........",
    "..fft......tffddddft........",
    "..ffft....ddhhhsbbbdd.......",
    "...ffft..ddbbbsbsbbbdd......",
    "...ffff.dbbbbsbsbbbbwkd.....",
    "....ffffbbbbbsbsbbbbkkbd....",
    "....ffffbbbbbsbsbbbbbbbd....",
    "...ffffflbbbsbsbbllllb......",
    "...ffft..lllbbbsblll........",
    "..ffft.....tffffft..........",
    "..fft.......tffft...........",
    ".tf..........tft............",
    ".t............t.............",
    "............................",
    "............................"
  }
};

// ================= 限定魚和鯊魚的貼圖（數字是各自的特別顏色，看 LIM_DIGIT） =================
const char* const LIM_SPRITES[13][FISH_H] = {
  // 萬聖節：骷髏魚
  {
    "............4...............",
    ".........4...4..4...........",
    "..........3..3...3..4444....",
    ".44....4..3..3...3.433333...",
    "4333....3..3..3..3.33333333.",
    "33333...3..3..3..33333wkk33.",
    ".33333..3..3..3..33333kkk333",
    "...3343343334333433333333333",
    "...335335333533353335333333.",
    ".33333..3..3..3..3.33355....",
    "33333...3..3..3..3.333..444.",
    "5333....3..3..3.3...33333333",
    ".55....5..3..3..3....555555.",
    ".........5...5..33..........",
    "............5..3.3..........",
    "...............5.5..........",
    "............................",
    "............................"
  },
  // 新年：財神魚
  {
    "...............1111.........",
    "..............222222........",
    "..............221122........",
    "..............222222........",
    ".ff.........11111111........",
    ".fff...ffff.44444444........",
    "..fff.dddddbbbbbbbbb........",
    "..ffffdbbbbhhbbbbbbbbb......",
    "...fffbb111bbbbbbbbwkbb.....",
    "...fffb11211bbbbbbbkkbb7....",
    "...fffb12221bbbbbbbbb77b....",
    "..ffffb11211bbbb44bb44b.....",
    "..fff.bb111bbb44b4444b44....",
    ".fff...bbbbbbb4..4..4..4....",
    ".ff.....11111......4........",
    "..........ff.......4........",
    "............................",
    "............................"
  },
  // 中秋：玉兔魚
  {
    "..........bbb...............",
    ".........b77bb..bbb.........",
    "..........b777bb77bb........",
    "...........bb777b777b.......",
    ".............bb77bb77b......",
    "..............bbbbbbbb......",
    "..bb.......hhhhhbbbbbbb.....",
    ".bhhb..bbbhhhhhhbbbbbbbb....",
    "bhhhbbbbbbbbbbbbbbbb22bbb...",
    "bhhhbbbbbbbbbbbbbbbb22bbb...",
    "bbhbbbbbbbbbbbbbbbbbbbb7b...",
    ".bbb.8bbbbbb88bbbbb77bbbb...",
    "......8bbbb8bb8bbbb77bbb....",
    ".......88bbb8bbbbbbbbbb.....",
    ".........888b88888888.......",
    "..........bb....bb..........",
    "............................",
    "............................"
  },
  // 端午：龍舟魚
  {
    "............................",
    "....................3.3.....",
    "..........8.......3113......",
    "..........8......311111.....",
    ".33...9...8...9.d1bbbbb.....",
    ".3133.9...8...9.dbbbwkbb....",
    "..3133b9b9b9b9b9dbbbkkbbb...",
    "...113bbbbbbbbbbbbbbbbbbb1..",
    "...3bb1b1b1b1b1bbbbb2222....",
    "..33bbbbbbbbbbbbbbb.2ww2....",
    ".313ddddddddddddddd.b222....",
    ".33..lllllllllllll...3......",
    "......9..9..9..9............",
    ".....9..9..9..9.............",
    "....8..8..8..8..............",
    "............................",
    "............................",
    "............................"
  },
  // 復活節：彩蛋魚
  {
    "............................",
    "............................",
    "...........33333............",
    ".........444444444..........",
    ".ff.....44144144144.........",
    ".fff...4444444444444........",
    "..fff.333333333333bbb.......",
    "..ffff225225225225bbwkb.....",
    "...fff252252252252bbkkbb....",
    "...fff225225225225bbbb7b....",
    "..ffff333333333333bbbbbb....",
    "..fff.666666666666bbbb......",
    ".fff...6616616616616b.......",
    ".ff.....66666666666.........",
    "..........6666666...........",
    "............................",
    "............................",
    "............................"
  },
  // 元宵：孔明燈魚
  {
    "........666666666666........",
    ".......66616666616666.......",
    "......6661666666616666......",
    "......6661666666616666......",
    ".ff...5551555555515555......",
    ".fff..5551555555515wk5......",
    "..ffff5551555555515kk5......",
    "...fff5551555555515577......",
    "..ffff.55515555515557.......",
    ".fff...88818888818888.......",
    ".ff....88818888818888.......",
    "........888188818888........",
    "........888188818888........",
    "........111111111111........",
    ".........1...22...1.........",
    "............2442............",
    ".............22.............",
    "............................"
  },
  // 春天：櫻花錦鯉
  {
    "............................",
    "............................",
    "............................",
    "..tt.......tttt.............",
    ".tfft....ttffffft...........",
    ".tffft..222222bbb22d........",
    "..tffftd2222222bb2222d......",
    "...fffbb222222bbb2222wkb....",
    "...fffbbb2222bbbbb22bkkbb...",
    "..tfffbbbbbbbb222bbbbb77b...",
    ".tffft..bbbbb2222bbbbbb8....",
    ".tfft.....tffbb22tffb..8....",
    "..tt.......tff....tff.......",
    "............tt.....tt.......",
    "............................",
    "............................",
    "............................",
    "............................"
  },
  // 夏天：螢火蟲魚
  {
    "............................",
    "....................1....1..",
    "...................1....1...",
    "..........ffff......1..1....",
    "........ffftfff.....1.1.....",
    ".......fffftffdddddd1d......",
    "..tt...ddffdbbbb77777dd.....",
    ".tfft.222bdbbbb7777777bd....",
    "..fff23332bdbbbb77777wkbd...",
    "...ff23332bdbbbbbbbbbkkbbd..",
    "..fff23332bdbbbbbbbbbbb8bb..",
    ".tfft.222ldllbbbbbbbb88bd...",
    "..tt....lldlllllllllbbd.....",
    "..........ddddddddddd.......",
    "............ff...ff.........",
    "............................",
    "............................",
    "............................"
  },
  // 秋天：楓葉魚
  {
    "............................",
    "......2.....................",
    ".....22........1............",
    "....2232......111.1.........",
    "....2322.1...11111..........",
    ".2..2232.11dd1111ddd........",
    "..222223.bbbbbbbbbbbdd......",
    ".22222223b1bbb1bbbbbwkb.....",
    "2333333331bb1bbbbbbbkkbb....",
    ".22222223b1bbb1bbbbbbb77b...",
    "..222223.bbb1bbbbbbbb77b....",
    ".2..2232.lllll1lllbbbbd.....",
    "....2322...lllllllll........",
    "....2232.....11..11.........",
    ".....22.......1...1.........",
    "......2.....................",
    "............................",
    "............................"
  },
  // 冬天：雪花魚
  {
    "............................",
    "...........3..3..3..........",
    "............33333...........",
    ".3..3....3.33533.3..........",
    "..3.3...ddhhhhhhhhd.........",
    "3.33..3dhhhh3hhhhhhd........",
    ".335533bhhh3h3hhhhbbbd......",
    "...3553bbb33533bbbbbwkbd....",
    ".3333333bb3555333bbbkkbb....",
    "...3553bbb33533bbbbbbb7b....",
    ".335533llll3l3lllllbbbb.....",
    "3.33..3lllll3lllllllld......",
    "..3.3...dllllllllld.........",
    ".3..3......3..3.............",
    "...........3..3.............",
    "............................",
    "............................",
    "............................"
  },
  // 聖誕：聖誕老人魚
  {
    "..............33333.........",
    "...........333333333........",
    ".........33333333333........",
    ".........11.33333333........",
    ".11......11.111111111.......",
    ".ff1...ddddd1111111111......",
    "..fff.dbb444bbbbbbbbbb......",
    "..fffddbb444bbbbbbbwkbb.....",
    "...fffbbb466bbbbbbbkkbbb....",
    "...fffbbb466bbbbbb111177....",
    "..fffbbbb444bbbbb1111111....",
    "..fff.bbb444bbbb11111111....",
    ".ff1...ll444llll1122111.....",
    ".11......llllll..11111......",
    "..........11.11...111.......",
    "..........ff.ff....1........",
    "............................",
    "............................"
  },
  // 新年：年獸魚
  {
    "....................1.......",
    "...................11.......",
    "..........3.3.3...111.1.....",
    "..3......323232322.11511....",
    ".323.....22222222bbbb555....",
    ".3223...2222222bbbbb5555b...",
    "..3223.dd26bb622bbbbbwkbbb..",
    "...322ddbbbb62b22bbbbkkbb77.",
    "..3223dbb6bbbbb222bbbbbbb77.",
    ".32223bbbbb6bbb2222bb44444..",
    "..3223lbbbbbbbb222b4545454..",
    "...322.llb6llbb22bbb444444..",
    "..323...lllllll222bb54545...",
    ".33......lll.ll32lbbbbbb....",
    "..........bb...3.bb.3.......",
    "..........15.....15.........",
    "............................",
    "............................"
  },
  // 鯊魚嘉賓：不會存檔，只是路過
  {
    "............................",
    ".t..........................",
    ".tt...........t.............",
    "..ft.........tf.............",
    "..fff.......fff.............",
    "...fff.....ffff.............",
    "...ffff..dddddddddd.........",
    "....fffddbbbbhhhhbbbddd.....",
    "....ffbbbbbbbbbbbbbbbbbbdd..",
    "....fbbbbbbbbbbdbdbbbwkbbbd.",
    "...fffsbbbbbbbbdbdbbbkkbbbbd",
    "..fff..sssbbbbbdbdbbbbbbbbs.",
    "..ff......sssssfffssssddds..",
    ".ft...........sfffsssssss...",
    "...............fff..........",
    "................ff..........",
    ".................t..........",
    "............................"
  }
};
const RGB LIM_PAL[13][3] = {                              // 身體、花紋、鰭
  {{70, 88, 112}, {255, 255, 255}, {212, 228, 240}},
  {{232, 34, 44}, {255, 214, 70}, {255, 186, 40}},
  {{238, 240, 255}, {255, 255, 255}, {230, 232, 250}},
  {{44, 176, 112}, {255, 214, 70}, {255, 186, 40}},
  {{255, 226, 150}, {255, 255, 255}, {255, 150, 190}},
  {{232, 110, 36}, {255, 200, 60}, {255, 150, 50}},
  {{250, 246, 240}, {255, 255, 255}, {255, 190, 206}},
  {{62, 84, 168}, {150, 180, 255}, {126, 170, 226}},
  {{255, 140, 44}, {255, 214, 110}, {230, 60, 30}},
  {{120, 184, 244}, {255, 255, 255}, {214, 240, 255}},
  {{226, 40, 48}, {255, 246, 240}, {246, 120, 110}},
  {{22, 158, 164}, {200, 250, 240}, {255, 130, 40}},
  {{96, 142, 186}, {240, 248, 255}, {70, 108, 150}}
};
const RGB LIM_DIGIT[13][9] = {                            // 貼圖裡 1～9 的顏色
  {{0, 0, 0}, {0, 0, 0}, {214, 230, 242}, {255, 255, 255}, {128, 156, 186}, {0, 0, 0}, {0, 0, 0}, {0, 0, 0}, {0, 0, 0}},
  {{255, 214, 60}, {200, 20, 34}, {0, 0, 0}, {34, 28, 36}, {0, 0, 0}, {255, 214, 176}, {255, 130, 120}, {0, 0, 0}, {0, 0, 0}},
  {{0, 0, 0}, {226, 40, 70}, {0, 0, 0}, {0, 0, 0}, {0, 0, 0}, {0, 0, 0}, {255, 160, 186}, {196, 202, 236}, {0, 0, 0}},
  {{255, 214, 60}, {226, 40, 50}, {255, 120, 40}, {0, 0, 0}, {0, 0, 0}, {0, 0, 0}, {0, 0, 0}, {214, 40, 40}, {236, 190, 120}},
  {{255, 255, 255}, {255, 214, 80}, {255, 255, 255}, {255, 130, 176}, {110, 200, 120}, {120, 190, 255}, {255, 130, 140}, {0, 0, 0}, {0, 0, 0}},
  {{140, 62, 26}, {255, 190, 50}, {0, 0, 0}, {255, 250, 210}, {250, 136, 46}, {206, 78, 28}, {255, 96, 80}, {255, 206, 110}, {0, 0, 0}},
  {{0, 0, 0}, {240, 66, 48}, {0, 0, 0}, {0, 0, 0}, {0, 0, 0}, {0, 0, 0}, {255, 170, 160}, {255, 200, 120}, {0, 0, 0}},
  {{110, 130, 200}, {196, 226, 60}, {240, 255, 150}, {0, 0, 0}, {0, 0, 0}, {0, 0, 0}, {240, 92, 72}, {255, 140, 160}, {0, 0, 0}},
  {{214, 48, 28}, {232, 58, 28}, {255, 196, 84}, {0, 0, 0}, {0, 0, 0}, {0, 0, 0}, {255, 96, 70}, {0, 0, 0}, {0, 0, 0}},
  {{0, 0, 0}, {0, 0, 0}, {255, 255, 255}, {0, 0, 0}, {150, 230, 255}, {0, 0, 0}, {255, 170, 196}, {0, 0, 0}, {0, 0, 0}},
  {{255, 255, 255}, {208, 220, 240}, {204, 20, 34}, {40, 32, 40}, {0, 0, 0}, {255, 208, 50}, {255, 150, 150}, {0, 0, 0}, {0, 0, 0}},
  {{255, 208, 50}, {222, 40, 44}, {255, 140, 36}, {110, 14, 30}, {255, 255, 255}, {130, 236, 214}, {255, 96, 90}, {0, 0, 0}, {0, 0, 0}},
  {{0, 0, 0}, {0, 0, 0}, {0, 0, 0}, {0, 0, 0}, {0, 0, 0}, {0, 0, 0}, {0, 0, 0}, {0, 0, 0}, {0, 0, 0}}
};
static inline const char *const *fishSprite(uint8_t sp) { return (sp > SP_DRAGON) ? LIM_SPRITES[sp - SP_SKELETON] : FISH_SPRITES[(sp == SP_RETIRED || sp == SP_DRAGON) ? 0 : sp]; }

// ================= 小螃蟹 4 動作貼圖 (18x12) =================
const char* const CRAB_SPRITES[4][CRAB_H] = {
  {
    ".cc............cc.",
    "c.cc..........cc.c",
    "c..c..wk..kw..c..c",
    ".cc...dk..kd...cc.",
    "..cc.drrrrrrd.cc..",
    "...cdrrrrrrrrdc...",
    "..ddrrrrrrrrrrdd..",
    ".d.drllrrrrllrd.d.",
    "d..ddllllllllld..d",
    ".d..d..d..d..d..d.",
    "d..d...d..d...d..d",
    ".................."
  },
  {
    "..cc..........cc..",
    ".ccc..........ccc.",
    ".c.c..wk..kw..c.c.",
    "..cc..dk..kd..cc..",
    "..cc.drrrrrrd.cc..",
    "...cdrrrrrrrrdc...",
    "..ddrrrrrrrrrrdd..",
    ".d.drllrrrrllrd.d.",
    "d..ddllllllllld..d",
    "d...d..d..d..d...d",
    ".d...d.d..d.d...d.",
    ".................."
  },
  {
    "....cc......cc....",
    "...c.cc....cc.c...",
    "...cc.c....c.cc...",
    "....ccwk..kwcc....",
    ".....cdk..kdc.....",
    "....drrrrrrrrd....",
    "..ddrrrrrrrrrrdd..",
    ".d.drllrrrrllrd.d.",
    "d..ddllllllllld..d",
    ".d..d..d..d..d..d.",
    ".d..d..d..d..d..d.",
    ".................."
  },
  {
    ".cc...............",
    "c.cc..............",
    "c..c..wk..kw......",
    ".cc...dk..kd......",
    "..cc.drrrrrrd.cc..",
    "...cdrrrrrrrrd.cc.",
    "..ddrrrrrrrrrrdc..",
    ".d.drllrrrrllrd...",
    ".d.ddllllllllldd..",
    "..d..d..d..d..d...",
    "..................",
    ".................."
  }
};

// ================= LovyanGFX 驅動設定 =================
class LGFX : public lgfx::LGFX_Device {
  lgfx::Panel_ST7789 _panel_instance;
  lgfx::Bus_SPI      _bus_instance;

public:
  LGFX(void) {
    {
      auto cfg = _bus_instance.config();
      cfg.spi_host    = SPI2_HOST; // ESP32-C3 硬體 SPI2
      cfg.spi_mode    = 3;
      cfg.freq_write  = LCD_SPI_HZ;
      cfg.spi_3wire   = false;
      cfg.use_lock    = true;
      cfg.dma_channel = SPI_DMA_CH_AUTO;                  // 讓硬體自己送畫面，晶片可以同時算下一張
      cfg.pin_sclk    = 4; // IO04 -> 螢幕 SCL
      cfg.pin_mosi    = 6; // IO06 -> 螢幕 SDA
      cfg.pin_miso    = -1;
      cfg.pin_dc      = 3; // IO03 -> 螢幕 DC
      _bus_instance.config(cfg);
      _panel_instance.setBus(&_bus_instance);
    }

    {
      auto cfg = _panel_instance.config();
      cfg.pin_cs        = 7; // IO07 -> 螢幕 CS
      cfg.pin_rst       = 5; // IO05 -> 螢幕 RST
      cfg.pin_busy      = -1;
      cfg.memory_width  = 240;
      cfg.memory_height = 320;
      cfg.panel_width   = SCREEN_W;
      cfg.panel_height  = SCREEN_H;
      cfg.offset_x      = 0;
      cfg.offset_y      = 0;
      cfg.invert        = true;
      cfg.rgb_order     = false;
      cfg.readable      = false;
      _panel_instance.config(cfg);
    }

    setPanel(&_panel_instance);
  }
};

LGFX tft;
LGFX_Sprite canvas(&tft);
// 固定在 .bss 靜態連續記憶體（115.2KB），徹底避開 ESP32-C3 heap 碎片化（不再發生 max=111KB 退回 8-bit 偏綠！）
alignas(4) static uint16_t canvasBuf[SCREEN_W * SCREEN_H];
Preferences prefs;

// ================= 高速繪圖：直接寫入畫布記憶體（結果與 canvas.fillRect 等逐像素相同） =================
static inline uint16_t swap565(uint16_t c) { return (uint16_t)((c >> 8) | (c << 8)); }

void pumpSend(); extern bool sendWaiting;
int gildAmt = 0;                                          // 現在畫的東西要變金多少（0~32）
int gildX = -999;                                         // 一道亮光掃到哪裡
uint16_t gildLit(uint16_t c) { const int k = gildAmt; return (min(31, (c >> 11) + (7 * k >> 5)) << 11) | (min(63, ((c >> 5) & 63) + (20 * k >> 5)) << 5) | min(31, (c & 31) + (7 * k >> 5)); }
uint16_t gildCol(uint16_t o) {
  const int L = ((o >> 11) * 154 + ((o >> 5) & 63) * 150 + (o & 31) * 58) >> 8, d = min(16, L + 1);      // L = 亮度 0~63；很暗的照樣暗，才會慢慢淡掉
  const int r = min(255, 60 + L * 4) * d >> 7, g = min(255, 28 + L * 3 + (L > 44 ? (L - 44) * 4 : 0)) * d >> 6, b = min(255, L > 36 ? (L - 36) * 6 : 4) * d >> 7, k = gildAmt, j = 32 - k;
  return ((((o >> 11) * j + r * k) >> 5) << 11) | (((((o >> 5) & 63) * j + g * k) >> 5) << 5) | (((o & 31) * j + b * k) >> 5);
}
void IRAM_ATTR cvFillRect(int x, int y, int w, int h, uint16_t color) {
  if (gildAmt) { color = gildCol(color); if (w < 24 && abs(x + (w >> 1) + (y >> 1) - gildX) < 5) color = gildLit(color); }
  if (sendWaiting) { static uint8_t tick = 0; if (!(++tick & 7)) pumpSend(); }      // 邊畫邊讓背景傳送接下去
  if (w < 0) { x += w; w = -w; }
  if (h < 0) { y += h; h = -h; }
  if (x < VIEW_X0) { w += x - VIEW_X0; x = VIEW_X0; }   // 只畫在透鏡看得到的範圍，和 canvas.setClipRect 一致
  if (y < VIEW_Y0) { h += y - VIEW_Y0; y = VIEW_Y0; }
  if (w > VIEW_X1 + 1 - x) w = VIEW_X1 + 1 - x;
  if (h > VIEW_Y1 + 1 - y) h = VIEW_Y1 + 1 - y;
  if (w <= 0 || h <= 0) return;
  uint16_t c = swap565(color);
  uint16_t *row = canvasBuf + y * SCREEN_W + x;
  do {
    uint16_t *p = row, *e = row + w;
    do { *p++ = c; } while (p != e);
    row += SCREEN_W;
  } while (--h);
}
static inline bool inView(int x, int y) { return x >= VIEW_X0 && x <= VIEW_X1 && y >= VIEW_Y0 && y <= VIEW_Y1; }
static inline void cvPixel(int x, int y, uint16_t color) {
  if (inView(x, y)) canvasBuf[y * SCREEN_W + x] = swap565(color);
}
void giPixel(int x, int y, uint16_t c) { cvPixel(x, y, gildAmt ? gildCol(c) : c); }      // 特效用的：會跟著魚一起變金
// 沒有 FPU，floorf／roundf 很慢；這兩個結果一樣
static inline int ifloor(float v) { int i = (int)v; return i - (v < (float)i); }
static inline int iround(float v) { return (int)(v + (v < 0.0f ? -0.5f : 0.5f)); }
// 和 canvas.fillCircle 畫出來一模一樣，但直接寫記憶體
void IRAM_ATTR cvFillCircle(int x, int y, int r, uint16_t color) {
  if (gildAmt) color = gildCol(color);
  if (r < 0 || x + r < VIEW_X0 || x - r > VIEW_X1 || y + r < VIEW_Y0 || y - r > VIEW_Y1) return;
  uint16_t c = swap565(color);
  auto span = [&](int yy, int half) {
    if (yy < VIEW_Y0 || yy > VIEW_Y1) return;
    int a = x - half, b = x + half;
    if (a < VIEW_X0) a = VIEW_X0;
    if (b > VIEW_X1) b = VIEW_X1;
    uint16_t *p = canvasBuf + yy * SCREEN_W + a;
    for (int n = b - a; n >= 0; n--) *p++ = c;
  };
  span(y, r);
  if (r == 0) return;
  int f = 1 - r, ddFy = -(r << 1), ddFx = 1, i = 0;
  do {
    while (f < 0) { f += (ddFx += 2); ++i; span(y + i, r); span(y - i, r); }
    f += (ddFy += 2);
    span(y + r, i); span(y - r, i);
  } while (i < --r);
}
// 和 canvas.drawLine 畫出來一模一樣
void IRAM_ATTR cvLine(int x0, int y0, int x1, int y1, uint16_t color) {
  if (gildAmt) color = gildCol(color);
  bool steep = abs(y1 - y0) > abs(x1 - x0);
  if (steep) { int q = x0; x0 = y0; y0 = q; q = x1; x1 = y1; y1 = q; }
  if (x0 > x1) { int q = x0; x0 = x1; x1 = q; q = y0; y0 = y1; y1 = q; }
  int dy = abs(y1 - y0), ystep = (y1 > y0) ? 1 : -1, dx = x1 - x0, err = dx >> 1;
  if (x0 >= (steep ? VIEW_Y0 : VIEW_X0) && x1 <= (steep ? VIEW_Y1 : VIEW_X1) && min(y0, y1) >= (steep ? VIEW_X0 : VIEW_Y0) && max(y0, y1) <= (steep ? VIEW_X1 : VIEW_Y1)) {      // 整條都看得見：直接沿著記憶體走
    const uint16_t c = swap565(color); const int go = steep ? SCREEN_W : 1, side = steep ? ystep : ystep * SCREEN_W;
    uint16_t *p = canvasBuf + (steep ? x0 * SCREEN_W + y0 : y0 * SCREEN_W + x0);
    for (int n = dx; n >= 0; n--, p += go) { *p = c; if ((err -= dy) < 0) { err += dx; p += side; } }
    return;
  }
  for (; x0 <= x1; x0++) {
    if (steep) cvPixel(y0, x0, color); else cvPixel(x0, y0, color);
    if ((err -= dy) < 0) { err += dx; y0 += ystep; }
  }
}
static inline void cvHLine(int x, int y, int w, uint16_t color) { cvFillRect(x, y, w, 1, color); }
static inline void cvVLine(int x, int y, int h, uint16_t color) { cvFillRect(x, y, 1, h, color); }

// ================= 差異更新：畫面切成 8x8 小格，只傳送和上一張不同的格子 =================
const int TILE_SZ = 8, TILE_COLS = SCREEN_W / TILE_SZ, TILE_ROWS = SCREEN_H / TILE_SZ;
typedef uint32_t __attribute__((may_alias)) pixpair_t; // 一次讀 2 個像素
static uint32_t tileHash[TILE_ROWS][TILE_COLS];
static bool     presentFull   = true;  // 直接畫過 tft 之後要設 true，強制整張重送
static uint32_t lastFullMs    = 0;
static uint32_t perfTilesSent = 0;

// 背景傳送：變動的格子先抄到小緩衝排隊，硬體自己送，晶片同時算下一張。WiFi 要用記憶體時就還回去，改用原本的送法
#if defined(CONFIG_IDF_TARGET_ESP32C3)
const int SEND_N = 5, SEND_JOBS = 128;                     // 幾塊緩衝、最多排幾段；一塊緩衝可以擠很多小段
struct SendJob { uint16_t *p; int16_t x, y, w; uint8_t c; };
static uint16_t *sendBuf[SEND_N]; static SendJob sendJob[SEND_JOBS];
static uint8_t sendHead = 0, sendTail = 0, sendCnt = 0;   // sendTail 起共 sendCnt 段還沒送完，第一段可能正在送
static uint8_t sendLeft[SEND_N], sendCur = 0; static int sendPos = 0;      // 每塊緩衝還有幾段沒送、現在填到哪一塊的哪裡
static bool sendOn = false, sendGoing = false; bool sendWaiting = false;      // sendWaiting：還有東西在排隊
bool wifiTrying = false;      // 正在背景重連 WiFi，記憶體要讓給它
#include <soc/spi_struct.h>
void IRAM_ATTR pumpSend() {                               // 上一段送完了就接著送下一段；常常叫一下就好，不會等
  if (!sendCnt || GPSPI2.cmd.usr) return;                 // 硬體還在送
  if (sendGoing) { sendGoing = false; sendLeft[sendJob[sendTail].c]--; sendTail = (sendTail + 1) % SEND_JOBS; if (!--sendCnt) { sendWaiting = false; return; } }
  const SendJob &j = sendJob[sendTail]; sendGoing = true;
  tft.pushImageDMA(j.x, j.y, j.w, TILE_SZ, (const lgfx::swap565_t *)j.p);
}
static inline bool sendRoom() { return !sendLeft[(sendCur + 1) % SEND_N] && sendCnt < SEND_JOBS - TILE_COLS / 2; }      // 再放一整排也不用等
static void drainSend() { while (sendCnt) pumpSend(); }
static bool sendReady() {
  const bool want = !wifiTrying && WiFi.getMode() == WIFI_OFF;
  if (want == sendOn) return sendOn;
  if (!want) { drainSend(); tft.endWrite(); for (auto &b : sendBuf) { heap_caps_free(b); b = nullptr; } sendOn = false; return false; }
  static uint32_t tryAt = 0; if (tryAt && millis() - tryAt < 5000UL) return false; tryAt = millis() | 1;
  bool ok = ESP.getFreeHeap() > 60000; for (auto &b : sendBuf) { b = ok ? (uint16_t *)heap_caps_malloc(SCREEN_W * TILE_SZ * 2, MALLOC_CAP_DMA) : nullptr; if (!b) ok = false; }
  if (!ok) { for (auto &b : sendBuf) { heap_caps_free(b); b = nullptr; } return false; }
  sendHead = sendTail = sendCnt = sendCur = 0; sendPos = 0; memset(sendLeft, 0, sizeof(sendLeft)); sendGoing = false; tft.startWrite(); return sendOn = true;
}
static void IRAM_ATTR queueSend(int x, int y, int w) {
  const int n = w * TILE_SZ;
  if (sendPos + n > SCREEN_W * TILE_SZ) { const int c = (sendCur + 1) % SEND_N; while (sendLeft[c]) pumpSend(); sendCur = c; sendPos = 0; }
  while (sendCnt >= SEND_JOBS) pumpSend();
  uint16_t *b = sendBuf[sendCur] + sendPos; sendPos += n;
  uint32_t *d = (uint32_t *)b; const uint16_t *src = canvasBuf + y * SCREEN_W + x;
  for (int r = 0; r < TILE_SZ; r++, src += SCREEN_W) { const pixpair_t *p = (const pixpair_t *)src; for (int k = w / 2; k > 0; k -= 4, d += 4, p += 4) { d[0] = p[0]; d[1] = p[1]; d[2] = p[2]; d[3] = p[3]; } }
  sendJob[sendHead] = {b, (int16_t)x, (int16_t)y, (int16_t)w, sendCur}; sendLeft[sendCur]++; sendHead = (sendHead + 1) % SEND_JOBS; sendCnt++; sendWaiting = true; pumpSend();
}
#else
bool sendWaiting = false, wifiTrying = false; void pumpSend() {}
static inline bool sendReady() { return false; }
static inline void queueSend(int, int, int) {}
#endif

static int presRow = -1, presForce = -1;                  // 送到第幾排，-1 = 送完了
static void IRAM_ATTR presentRow(int ty, bool bg) {
  int runStart = -1, last = 0;                            // 中間只隔一格沒變的就一起送，比分兩次快
  for (int tx = 0; tx <= TILE_COLS; tx++) {
    bool dirty = false;
    if (tx < TILE_COLS) {
      const uint16_t *src = canvasBuf + ty * TILE_SZ * SCREEN_W + tx * TILE_SZ;
      uint32_t h = 2166136261UL;
      for (int y = 0; y < TILE_SZ; y++, src += SCREEN_W) {
        const pixpair_t *p = (const pixpair_t *)src;
        _Pragma("GCC unroll 4") for (int k = 0; k < TILE_SZ / 2; k++) h = (((h << 13) | (h >> 19)) ^ p[k]) * 0x9E3779B1UL;
      }
      dirty = presentFull || ty == presForce || (h != tileHash[ty][tx]);
      tileHash[ty][tx] = h;
    }
    if (dirty) {
      if (runStart < 0) runStart = tx;
      last = tx; perfTilesSent++;
    } else if (runStart >= 0 && (tx - last > 1 || tx >= TILE_COLS)) {
      if (bg) queueSend(runStart * TILE_SZ, ty * TILE_SZ, (last + 1 - runStart) * TILE_SZ);
      else { tft.setClipRect(runStart * TILE_SZ, ty * TILE_SZ, (last + 1 - runStart) * TILE_SZ, TILE_SZ); canvas.pushSprite(0, 0); }
      runStart = -1;
    }
  }
}
static void presentBegin() {
  uint32_t nowMs = millis();
  static int nextRow = 0;                                 // 每 10 秒把整張輪流重送一遍（一次只送一排），修正殘影又不會頓一下
  presForce = -1;
  if (nowMs - lastFullMs >= 10000UL / TILE_ROWS) { lastFullMs = nowMs; presForce = nextRow; nextRow = (nextRow + 1) % TILE_ROWS; }
}
void presentCanvas() {
  const bool bg = sendReady(); presentBegin();
  if (!bg) tft.startWrite();
  for (int ty = 0; ty < TILE_ROWS; ty++) presentRow(ty, bg);
  if (!bg) { tft.clearClipRect(); tft.endWrite(); }
  presentFull = false;
}
#if defined(CONFIG_IDF_TARGET_ESP32C3)
// 分段送：排隊滿了就先去做別的事，之後再接著送；畫下一張之前一定要 presentStep(true) 送完
void presentStep(bool all) {
  while (presRow >= 0) {
    pumpSend(); if (!all && !sendRoom()) return;
    presentRow(presRow, true); if (++presRow >= TILE_ROWS) { presRow = -1; presentFull = false; }
  }
  pumpSend();
}
void presentStart() { if (!sendReady()) { presentCanvas(); return; } presentBegin(); presRow = 0; presentStep(false); }
#else
void presentStep(bool) {}
void presentStart() { presentCanvas(); }
#endif

// ================= 過場：一波帶泡泡的海水往上刷過去 =================
// 水的上面是舊畫面、下面是新畫面，兩邊都還在動；整個畫面被水蓋住的那一瞬間才換，所以看不到「跳一下」
const float WIPE_SEC = 1.15f;
float wipePos = -1.0f;                                    // -1 = 沒有過場；0~1 = 進度，0.5 = 剛好全部蓋住
static inline bool wiping() { return wipePos >= 0.0f; }
void startWipe() { if (!wiping()) wipePos = 0.0f; }

// 往前走一步；回傳 true 的那一張 = 畫面全蓋住，現在換內容
bool stepWipe(float dt) {
  if (!wiping()) return false;
  float next = wipePos + min(0.05f, dt) / WIPE_SEC;
  if (wipePos < 0.5f && next >= 0.5f) { wipePos = 0.5f; return true; }
  wipePos = (next >= 1.0f) ? -1.0f : next;
  return false;
}

static inline uint16_t mix565(uint16_t a, uint16_t b, uint32_t k) {   // k：0 = a、32 = b
  uint32_t x = (a | ((uint32_t)a << 16)) & 0x07E0F81FUL, y = (b | ((uint32_t)b << 16)) & 0x07E0F81FUL;
  x = ((x * (32 - k) + y * k) >> 5) & 0x07E0F81FUL;
  return (uint16_t)(x | (x >> 16));
}

// 暫存一塊畫面：分成很多小塊存，不需要一大塊連續的記憶體；要不到就是 false
struct RowKeep {
  uint16_t *b[32]; uint8_t n = 0, sh = 0; int w = 0;
  bool make(int W, int H) {
    w = W; sh = 0; while (sh < 5 && (W << (sh + 1)) <= 1536) sh++;
    const int need = (H + (1 << sh) - 1) >> sh; if (W <= 0 || H <= 0 || need > 32) return false;
    while (n < need) { b[n] = (uint16_t *)malloc((W << sh) * 2); if (!b[n]) { drop(); return false; } n++; }
    return true;
  }
  void drop() { while (n) free(b[--n]); }
  explicit operator bool() const { return n; }
  uint16_t *operator()(int r) const { return b[r >> sh] + (r & ((1 << sh) - 1)) * w; }
  ~RowKeep() { drop(); }
};
float fastSin(float x);
void drawWipe(float t) {
  if (!wiping()) return;
  const int SOFT = 44;                                    // 水的邊緣有多柔
  float s = wipePos * wipePos * (3.0f - 2.0f * wipePos);  // 慢慢起步、中間快、慢慢收
  float front = VIEW_Y1 + 8.0f - s * 572.0f, tail = front + 331.0f;
  int16_t wave[SCREEN_W];
  for (int x = VIEW_X0; x <= VIEW_X1; x++) wave[x] = (int16_t)(fastSin(x * 0.045f + t * 3.0f) * 7.0f + fastSin(x * 0.10f - t * 4.2f) * 3.0f);
  int f = (int)front, b = (int)tail;
  for (int y = max(VIEW_Y0, f - 11); y <= min(VIEW_Y1, b + 11); y++) {
    int d = (y - VIEW_Y0) * 256 / VIEW_H;                 // 上亮下暗的海水
    uint16_t water = canvas.color565(26 - ((20 * d) >> 8), 122 - ((82 * d) >> 8), 172 - ((96 * d) >> 8)), sw = swap565(water);
    uint16_t *row = canvasBuf + y * SCREEN_W;
    for (int x = VIEW_X0; x <= VIEW_X1; x++) {
      int k = min(y - f - wave[x], b + wave[SCREEN_W - 1 - x < VIEW_X0 ? VIEW_X0 : min(VIEW_X1, SCREEN_W - 1 - x)] - y);
      if (k <= 0) continue;
      if (k >= SOFT) row[x] = sw;
      else row[x] = swap565(mix565(swap565(row[x]), water, (uint32_t)(k * 32 / SOFT)));
    }
  }
  for (int i = 0; i < 34; i++) {                          // 跟著水一起衝上去的泡泡，前後兩道邊緣都有
    float edge = (i & 1) ? tail - 22.0f : front + 20.0f;
    int r = 2 + (i * 7) % 6;
    int x = VIEW_X0 + 6 + (i * 53) % (VIEW_W - 12) + (int)(fastSin(t * 5.0f + i * 1.7f) * 4.0f);
    int y = (int)(edge + ((i * 37) % 60) - 30 - (s - 0.5f) * (10 + (i * 11) % 50));
    if (y < VIEW_Y0 - r || y > VIEW_Y1 + r) continue;
    canvas.drawCircle(x, y, r, canvas.color565(168, 228, 250));
    if (r > 3) canvas.fillCircle(x - r / 3, y - r / 3, 1, TFT_WHITE);
  }
}

// 把 y0~y1 這幾列變暗（a：0 = 全黑、1 = 不變），上下邊緣漸層
void dimRows(int y0, int y1, float a) {
  if (a >= 0.99f) return;
  for (int y = max(VIEW_Y0, y0); y <= min(VIEW_Y1, y1); y++) {
    float e = min(1.0f, (min(y - y0, y1 - y) + 1) / 8.0f);
    uint32_t k = (uint32_t)((1.0f - (1.0f - a) * e) * 32.0f + 0.5f);
    uint16_t *p = canvasBuf + y * SCREEN_W + VIEW_X0;
    for (int n = VIEW_W; n > 0; n--, p++) if (*p) *p = swap565(mix565(0, swap565(*p), k));
  }
}

// ================= 影格率無關的機率與累加工具 =================
// 原本「每張畫面 1/n 機率」是在約 22 FPS 下調出來的；換算後不論幾 FPS，特效密度都一樣
const float REF_FPS = 22.0f;
float gFrameScale = 1.0f;   // 這張畫面相當於幾張「原本的畫面」
float gSlowDt     = 0.0f;   // 以 0.25 秒為單位發放的時間（給年齡等很大的 float 累加用）
bool chance(int n) { return random(0, (long)n * 256L) < (long)(gFrameScale * 256.0f); }

float       sinLUT[256];
int32_t     sinQ[256];                                   // 同一張表，定點版
GrassBlade  blades[NUM_BLADES];
Fish        fishes[MAX_FISH];
Crab        crab;
Crab        corpseCrab;
TankJelly   tankJelly;
Egg         eggs[MAX_EGGS];
Food        foods[MAX_FOOD];
Bubble      bubbles[NUM_BUBBLES];
Heart       hearts[MAX_HEARTS];
Ripple      ripples[MAX_RIPPLES];
Sparkle     sparkles[MAX_SPARKLES];
WispyCloud  clouds[MAX_CLOUDS];
// 孵化的過渡：蛋殼裂開分成兩半，小魚從蛋黃的大小慢慢長出來
const float BIRTH_SEC = 1.3f;
struct HatchShell { bool active, rare; float x, y, t; RGB col; };
HatchShell  hatchShells[MAX_EGGS];
float       fishBirth[MAX_FISH];                          // 還有幾秒才長到正常大小（0 = 平常）
bool        dgFresh = false;                              // 剛孵出神龍：身體從蛋的位置重新排
Zzz         zzzs[MAX_ZZZ];
AngryMark   angryMarks[MAX_ANGRY];
TrimLeaf    trimLeaves[MAX_TRIMLEAF];
MatingEvent mating = {false, -1, -1, 0, 0, 0, 0, 0};

bool btnWasDown        = false;
unsigned long btnDownTime = 0;
bool longPress = false;
bool resetHandled      = false;
unsigned long lastUpdateMs = 0;
unsigned long lastSaveMs   = 0;
unsigned long emptySinceMs = 0;
bool dirtyNeedSave = false;
uint8_t wipeAction = 0;                  // 過場蓋住畫面時要做的事：2 = 重置魚缸、4 = 慶生收場
FwRocket    fwRockets[MAX_FW_ROCKETS];
FwSpark     fwSparks[MAX_FW_SPARKS];
float       fwSpawnTimer = 0.0f;
int         nyeLastSec   = -1;
float       nyePulse     = 0.0f;
bool        timeSynced   = false;
bool        wifiSaved    = false;   // 存過熱點帳密，之後才能在背景自動重連
float dgVoidT = 0.0f;              // 星空龍的黑洞形態還剩幾秒（吃下黑洞後開始）
float dragonFarewellDelay = -1.0f; // >= 0 代表主人已餵魚，倒數結束啟動神龍告別飛昇

// ================= 高速三角函數與鮮亮寶石色彩工具 =================
int32_t IRAM_ATTR q16Bits(uint32_t b) {          // 直接拆開浮點數的位元，比乘 65536 再轉整數快
  int e = (int)((b >> 23) & 255) - 134;                  // 127 + 23 - 16
  uint32_t m = (b & 0x7FFFFF) | 0x800000;
  int32_t  r = (e <= -24) ? 0 : (e < 0) ? (int32_t)(m >> -e) : (e < 8) ? (int32_t)(m << e) : 0x7FFFFFFF;
  return (b >> 31) ? -r : r;
}
q16 IRAM_ATTR operator/(q16 a, q16 b) {                     // 只用 32 位元的硬體除法
  uint32_t n = (a.v < 0) ? -(uint32_t)a.v : (uint32_t)a.v, d = (b.v < 0) ? -(uint32_t)b.v : (uint32_t)b.v;
  if (n == 0 || d == 0) return q16::raw(0);
  int sh = min(16, __builtin_clz(n));
  uint32_t dd = d >> (16 - sh); if (dd == 0) dd = 1;
  int32_t r = (int32_t)((n << sh) / dd);
  return q16::raw(((a.v ^ b.v) < 0) ? -r : r);
}
void initMathLUTs() {
  for (int i = 0; i < 256; i++) sinLUT[i] = sinf((i / 256.0f) * 6.2831853f);
  for (int i = 0; i < 256; i++) sinQ[i] = (int32_t)(sinLUT[i] * 65536.0f);
}
inline float fastSin(float rad) { return sinLUT[(int)(rad * 40.7436654f) & 255]; }
inline float fastCos(float rad) { return sinLUT[((int)(rad * 40.7436654f) + 64) & 255]; }
static inline q16 fastSin(q16 rad) { return q16::raw(sinQ[(uint8_t)(((int64_t)rad.v * 2670177) >> 32)]); }
static inline q16 fastCos(q16 rad) { return q16::raw(sinQ[(uint8_t)((((int64_t)rad.v * 2670177) >> 32) + 64)]); }
static inline q16 qAng(float a) { return q16(a - 6.2831853f * (int)(a * 0.15915494f)); }   // 很大的角度先收回一圈以內
static inline q16 max(q16 a, q16 b) { return (a.v > b.v) ? a : b; }
static inline q16 min(q16 a, q16 b) { return (a.v < b.v) ? a : b; }
static inline q16 fabsf(q16 a) { return q16::raw(a.v < 0 ? -a.v : a.v); }
static inline int ifloor(q16 a) { return a.v >> 16; }
static inline int iround(q16 a) { return (int)(a + ((a.v < 0) ? q16(-0.5f) : q16(0.5f))); }
static inline q16 roundf(q16 a) { return q16(iround(a)); }
static inline uint32_t isqrt32(uint32_t n) {
  uint32_t r = 0, b = 1UL << 30;
  while (b > n) b >>= 2;
  while (b) { if (n >= r + b) { n -= r + b; r = (r >> 1) + b; } else r >>= 1; b >>= 2; }
  return r;
}
static inline q16 sqrtf(q16 a) {                           // 開根號：先放大到用滿 32 位元
  if (a.v <= 0) return q16(0);
  int sh = __builtin_clz((uint32_t)a.v) & ~1;
  uint32_t r = isqrt32((uint32_t)a.v << sh);               // sqrt(v * 2^sh)；要的是 sqrt(v) * 2^8
  int k = 8 - sh / 2;
  return q16::raw(k >= 0 ? r << k : r >> -k);
}
static inline q16 qLen(q16 x, q16 y) {                     // 兩點距離
  uint32_t a = (x.v < 0) ? -x.v : x.v, b = (y.v < 0) ? -y.v : y.v, m = a | b;
  if (m == 0) return q16(0);
  int k = 17 - __builtin_clz(m);                           // 讓平方和剛好放得進 32 位元
  if (k > 0) { a >>= k; b >>= k; } else { a <<= -k; b <<= -k; }
  uint32_t r = isqrt32(a * a + b * b);
  return q16::raw(k > 0 ? r << k : r >> -k);
}
inline uint8_t clampU8(int v) { return (uint8_t)constrain(v, 0, 255); }
inline uint8_t dgVar(uint8_t v) { return v > 4 ? 0 : v; }      // 龍的種類：0 金、1 白、2 紅、3 藍、4 星空
inline bool isRareSpecies(uint8_t sp) { return (sp >= SP_SAKURA); }
inline bool isLimitedSpecies(uint8_t sp) { return sp == SP_ICE || (sp > SP_DRAGON && sp != SP_SHARK); }   // 節日、季節限定
inline bool isSeasonSpecies(uint8_t sp)  { return sp >= SP_KOI && sp <= SP_SNOW; }                      // 季節魚：跟普通魚一起算在 5 條裡
inline bool isHolidaySpecies(uint8_t sp) { return isLimitedSpecies(sp) && !isSeasonSpecies(sp); }       // 節日魚：佔額外的 1 條
inline bool isInputDown() {
  return (digitalRead(BTN_PIN) == LOW) || (digitalRead(TOUCH_PIN) == HIGH);
}

// ================= 生命階段與縮放 =================
inline float getAgeRatio(const Fish &f) { return constrain(f.age / f.maxAge, 0.0f, 1.0f); }
inline int getLifeStage(const Fish &f) {
  float r = getAgeRatio(f);
  if (r < 0.16f) return 1;
  if (r < 0.36f) return 2;
  if (r < 0.80f) return 3;
  return 4;
}
inline float getBirthScale(const Fish &f) {
  int i = (int)(&f - fishes);
  if (i < 0 || i >= MAX_FISH || fishBirth[i] <= 0.0f) return 1.0f;
  float p = constrain(1.0f - fishBirth[i] / BIRTH_SEC, 0.0f, 1.0f);
  return 0.20f + 0.80f * p * p * (3.0f - 2.0f * p);
}
float farewellZoom = 1.0f;       // 告別時越飛越遠，魚跟著縮小
inline float getFishScale(const Fish &f) {
  float r = getAgeRatio(f);
  return ((r < 0.38f) ? (0.50f + (r / 0.38f) * 0.50f) : 1.00f) * getBirthScale(f) * farewellZoom;
}
inline float getHungryT(const Fish &f) {
  return (f.fullness < HUNGRY_THRESHOLD) ? constrain((HUNGRY_THRESHOLD - f.fullness) / HUNGRY_THRESHOLD, 0.0f, 1.0f) : 0.0f;
}

void spawnAngryMark(float x, float y);
void drawAngryMarks(float t);

// 完全側面時抽下一次轉身的方向：一半往前（看得到臉）、一半往後（看得到背）。轉到一半不會改
static void rollTurnSide(Fish &f) {
  const bool still = fabsf(f.turnScale) > 0.99f && fabsf(f.spine[7] - f.turnScale) < 0.02f;
  if (!still) f.turnRoll = false;
  else if (!f.turnRoll) { f.turnRoll = true; f.turnBack = f.species != SP_DRAGON && random(0, 2) == 0; }
}

RGB hsvToRgb(float h, float s, float v) {
  h -= 360.0f * (int)(h * (1.0f / 360.0f)); // 取代很慢的 fmodf
  if (h < 0) h += 360.0f;
  float c = v * s;
  float h6 = h * (1.0f / 60.0f);
  float x = c * (1.0f - fabsf(h6 - 2.0f * (int)(h6 * 0.5f) - 1.0f));
  float m = v - c;
  float r = 0, g = 0, b = 0;
  if      (h < 60)  { r = c; g = x; b = 0; }
  else if (h < 120) { r = x; g = c; b = 0; }
  else if (h < 180) { r = 0; g = c; b = x; }
  else if (h < 240) { r = 0; g = x; b = c; }
  else if (h < 300) { r = x; g = 0; b = c; }
  else              { r = c; g = 0; b = x; }
  return {clampU8((int)((r + m) * 255)), clampU8((int)((g + m) * 255)), clampU8((int)((b + m) * 255))};
}

RGB inheritVividRGB(RGB a, RGB b) {
  RGB base = (random(0, 2) == 0) ? a : b;
  int r  = (int)base.r + random(-14, 15);
  int g  = (int)base.g + random(-14, 15);
  int bl = (int)base.b + random(-14, 15);
  int mx = max(r, max(g, bl));
  if (mx < 225) {
    int boost = 232 - mx;
    if (r == mx) r += boost; else if (g == mx) g += boost; else bl += boost;
  }
  return {clampU8(r), clampU8(g), clampU8(bl)};
}

inline RGB tintRGB(RGB c, float mult, int add) {
  return {clampU8((int)(c.r * mult) + add), clampU8((int)(c.g * mult) + add), clampU8((int)(c.b * mult) + add)};
}

uint16_t toJewelColor(RGB c, float ageRatio, float hungryT, float brightness) {
  float r = c.r, g = c.g, b = c.b;
  if (hungryT > 0.01f) {
    float avg  = (r + g + b) * 0.333f;
    float pale = min(225.0f, avg * 0.72f + 78.0f);
    float mixH = hungryT * 0.50f;
    r = r * (1.0f - mixH) + pale * mixH;
    g = g * (1.0f - mixH) + pale * mixH;
    b = b * (1.0f - mixH) + pale * mixH;
    brightness *= (1.0f - hungryT * 0.16f);
  }
  if (ageRatio > 0.80f) {
    float elderT = constrain((ageRatio - 0.80f) / 0.20f, 0.0f, 1.0f) * 0.58f;
    r = r * (1.0f - elderT) + 215.0f * elderT;
    g = g * (1.0f - elderT) + 222.0f * elderT;
    b = b * (1.0f - elderT) + 232.0f * elderT;
  }
  return canvas.color565(clampU8((int)(r * brightness)), clampU8((int)(g * brightness)), clampU8((int)(b * brightness)));
}

// 定點版
RGB hungryRGB(RGB c, float h) {                           // 餓了變淺，和普通魚一樣
  const float p = min(225.0f, (c.r + c.g + c.b) * 0.24f + 78.0f), m = h * 0.5f, k = 1.0f - h * 0.16f;
  return {(uint8_t)((c.r * (1 - m) + p * m) * k), (uint8_t)((c.g * (1 - m) + p * m) * k), (uint8_t)((c.b * (1 - m) + p * m) * k)};
}
RGB hsvToRgb(q16 h, q16 s, q16 v) {
  h -= 360 * ((int)h / 360);
  if (h < 0) h += 360.0f;
  q16 c = v * s;
  q16 h6 = h * (1.0f / 60.0f);
  q16 x = c * (1.0f - fabsf(h6 - 2.0f * (int)(h6 * 0.5f) - 1.0f));
  q16 m = v - c;
  q16 r = 0, g = 0, b = 0;
  if      (h < 60)  { r = c; g = x; b = 0; }
  else if (h < 120) { r = x; g = c; b = 0; }
  else if (h < 180) { r = 0; g = c; b = x; }
  else if (h < 240) { r = 0; g = x; b = c; }
  else if (h < 300) { r = x; g = 0; b = c; }
  else              { r = c; g = 0; b = x; }
  return {clampU8((int)((r + m) * 255)), clampU8((int)((g + m) * 255)), clampU8((int)((b + m) * 255))};
}
static inline RGB tintQ(RGB c, q16 mult, int add) {
  return {clampU8((int)(c.r * mult) + add), clampU8((int)(c.g * mult) + add), clampU8((int)(c.b * mult) + add)};
}
uint16_t toJewelColor(RGB c, q16 ageRatio, q16 hungryT, q16 brightness) {
  q16 r = c.r, g = c.g, b = c.b;
  if (hungryT > 0.01f) {
    q16 avg  = (r + g + b) * 0.333f;
    q16 pale = min(225.0f, avg * 0.72f + 78.0f);
    q16 mixH = hungryT * 0.50f;
    r = r * (1.0f - mixH) + pale * mixH;
    g = g * (1.0f - mixH) + pale * mixH;
    b = b * (1.0f - mixH) + pale * mixH;
    brightness *= (1.0f - hungryT * 0.16f);
  }
  if (ageRatio > 0.80f) {
    q16 elderT = constrain((ageRatio - 0.80f) / 0.20f, 0.0f, 1.0f) * 0.58f;
    r = r * (1.0f - elderT) + 215.0f * elderT;
    g = g * (1.0f - elderT) + 222.0f * elderT;
    b = b * (1.0f - elderT) + 232.0f * elderT;
  }
  return canvas.color565(clampU8((int)(r * brightness)), clampU8((int)(g * brightness)), clampU8((int)(b * brightness)));
}

void getSpeciesPalette(uint8_t sp, uint8_t variant, RGB &body, RGB &stripe, RGB &fin) {
  switch (sp) {
    case SP_CLOWN:
      body = {255, 115, 35};  stripe = {255, 250, 245}; fin = {255, 175, 58};  break;
    case SP_TETRA:
      body = {65,  198, 248}; stripe = {52,  248, 255}; fin = {255, 68,  72};  break;
    case SP_BUTTERFLY:
      body = {255, 218, 65};  stripe = {42,  78,  128}; fin = {95,  218, 250}; break;
    case SP_SAKURA:
      body = {255, 115, 175}; stripe = {255, 232, 246}; fin = {255, 165, 218}; break;
    case SP_BETTA:
      if (variant == 0) {
        body = {255, 125, 188}; stripe = {182, 120, 252}; fin = {78, 215, 255};
      } else {
        body = {88, 198, 255};  stripe = {175, 132, 252}; fin = {255, 132, 195};
      }
      break;
    case SP_ICE:
      body = {75,  205, 255}; stripe = {245, 254, 255}; fin = {175, 244, 255}; break;
    case SP_DRAGON:
      switch (dgVar(variant)) {                              // 和 DRAGON_PAL 的身體／亮部／鰭同色
        case 0:  body = {255, 196, 24};  stripe = {255, 238, 130}; fin = {255, 96,  28};  break;   // 金
        case 1:  body = {232, 240, 255}; stripe = {255, 255, 255}; fin = {140, 215, 255}; break;   // 白
        case 2:  body = {232, 26,  58};  stripe = {255, 130, 150}; fin = {255, 190, 30};  break;   // 紅
        case 3:  body = {34,  118, 255}; stripe = {140, 212, 255}; fin = {60,  232, 240}; break;   // 藍
        default: body = {126, 66,  226}; stripe = {200, 156, 255}; fin = {255, 92,  200}; break;   // 星空
      }
      break;
    default:
      if (sp > SP_DRAGON) { const RGB *p = LIM_PAL[sp - SP_SKELETON]; body = p[0]; stripe = p[1]; fin = p[2]; }
      break;
  }
}


RGB getSpeciesThemeRGB(uint8_t sp, float t) {
  switch (sp) {
    case SP_CLOWN:     return {255, 115, 35};
    case SP_TETRA:     return {52,  248, 255};
    case SP_BUTTERFLY: return {255, 218, 65};
    case SP_SAKURA:    return {255, 145, 210};
    case SP_BETTA:     return {195, 155, 255};
    case SP_SKELETON:  return {60,  240, 110};
    case SP_FORTUNE:   return {255, 200, 40};
    case SP_RABBIT:    return {255, 236, 190};
    case SP_DRAGONBOAT: return {60, 210, 140};
    case SP_EGGFISH:   return {255, 150, 190};
    case SP_SKYLAMP:   return {255, 150, 50};
    case SP_KOI:       return {255, 110, 90};
    case SP_FIREFLY:   return {200, 240, 70};
    case SP_MAPLE:     return {240, 100, 40};
    case SP_SNOW:      return {170, 225, 255};
    case SP_SANTA:     return {255, 80, 80};
    case SP_NIAN:      return {40, 190, 190};
    case SP_DRAGON:    return {255, 196, 24};
    default:           return {120, 232, 255};
  }
}

// 蛋的顏色 = 孵出來那條魚的顏色（普通魚的顏色會遺傳爸媽，所以看蛋裡存的顏色，不看物種）
bool eggDisguised(const Egg &e); uint8_t eggDisguise(const Egg &e); float eggDisguiseSec();
RGB getEggRGB(const Egg &e, float t) {
  if (eggDisguised(e)) { RGB b, s, f; getSpeciesPalette(eggDisguise(e), 0, b, s, f); return b; }
  if (isLimitedSpecies(e.species)) return getSpeciesThemeRGB(e.species, t);
  if (e.species != SP_DRAGON) return e.body;
  RGB b, s, f;
  getSpeciesPalette(SP_DRAGON, e.variant, b, s, f);       // 舊存檔裡的龍蛋顏色都是金的，照種類重新查
  return b;
}

// ================= 特效粒子工具 =================
void spawnHeart(float x, float y) {
  for (int i = 0; i < MAX_HEARTS; i++) {
    if (!hearts[i].active) { hearts[i] = {true, x, y, -0.58f, 42.0f}; return; }
  }
}
void spawnRipple(float x, float maxR) {
  for (int i = 0; i < MAX_RIPPLES; i++) {
    if (!ripples[i].active) { ripples[i] = {true, x, 2.0f, maxR}; return; }
  }
}
void spawnSparkleVel(float x, float y, float vx, float vy, RGB col, uint8_t sz, float life, bool isSnow = false) {
  for (int i = 0; i < MAX_SPARKLES; i++) {
    if (!sparkles[i].active) {
      sparkles[i] = {true, isSnow, x, y, vx, vy, life, life, col, sz};
      return;
    }
  }
}
void spawnWispyCloud(float x, float y, float vx, float vy, RGB shade, RGB body, RGB top, float life) {
  for (int i = 0; i < MAX_CLOUDS; i++) {
    if (!clouds[i].active) {
      clouds[i] = {true, (random(0, 2) == 1), x, y, vx, vy, life, life, shade, body, top};
      return;
    }
  }
}

void spawnRareDeathBurst(float x, float y, uint8_t sp, float t) {
  if (sp == SP_DRAGON) return;
  if (sp == SP_SAKURA) {
    for (int k = 0; k < 10; k++) {
      float ang = k * (6.283185f / 10.0f);
      RGB c = (k % 2 == 0) ? RGB{255, 150, 212} : RGB{255, 232, 246};
      spawnSparkleVel(x, y, fastCos(ang) * 0.90f, fastSin(ang) * 0.90f - 0.3f, c, 3, 34.0f, false);
    }
  } else if (sp == SP_BETTA) {
    for (int k = 0; k < 5; k++) {
      if (k % 2 == 0) spawnWispyCloud(x + random(-14, 15), y + random(-5, 10), random(-4, 5) * 0.05f, -0.40f, {180, 88, 145}, {238, 152, 205}, {255, 226, 242}, 38.0f);
      else            spawnWispyCloud(x + random(-14, 15), y + random(-5, 10), random(-4, 5) * 0.05f, -0.40f, {68, 138, 208}, {125, 205, 248}, {225, 246, 255}, 38.0f);
    }
    for (int k = 0; k < 10; k++) {
      float ang = k * (6.283185f / 10.0f);
      RGB c = (k % 2 == 0) ? RGB{255, 145, 205} : RGB{95, 215, 255};
      spawnSparkleVel(x, y, fastCos(ang) * 0.98f, fastSin(ang) * 0.98f - 0.3f, c, 3, 36.0f, false);
    }
  }                                                       // 限定魚有自己的告別，看 drawFarewellScene
}

void spawnZzz(float x, float y, uint8_t sz) {
  for (int i = 0; i < MAX_ZZZ; i++) {
    if (!zzzs[i].active) { zzzs[i] = {true, x, y, 0.14f, -0.32f, 52.0f, 52.0f, sz}; return; }
  }
}
void spawnTrimLeaves(float x, float y, uint16_t col) {
  for (int k = 0; k < 4; k++) {
    for (int i = 0; i < MAX_TRIMLEAF; i++) {
      if (!trimLeaves[i].active) {
        trimLeaves[i] = {true, x + random(-5, 6), y + random(-6, 4), (random(-8, 9) * 0.06f), -0.35f - random(0, 5) * 0.07f, 48.0f, 48.0f, col};
        break;
      }
    }
  }
}
void spawnBubbleAt(float x, float y, bool isSpirit) {
  int idx = random(0, NUM_BUBBLES);
  bubbles[idx] = {x + random(-4, 5), y, 0.75f + random(0, 5) * 0.1f, (float)random(2, 4), 0.0f, isSpirit};
}
void spawnAngryMark(float x, float y) {
  for (int i = 0; i < MAX_ANGRY; i++) {
    if (!angryMarks[i].active) {
      angryMarks[i] = {true, x, y, -0.28f, 44.0f, 44.0f};
      return;
    }
  }
}
// ---- 一天半沒餵就會死，死掉的往下沉 ----
const float STARVE_SEC = DEMO_FAST_MODE ? 90.0f : (36.0f * 3600.0f);
float unfedT[MAX_FISH] = {}, sinkT[MAX_FISH] = {};        // 多久沒餵了；死掉幾秒了（-1 = 活著，或是告別時結成冰的冰魚）
float hintT[MAX_FISH] = {}, yawnT[MAX_FISH] = {};         // 還有幾秒做下一次提示；哈欠打到第幾秒（0 = 沒在打）
float yawnK = 0.0f;                                       // 正在畫的這條魚嘴巴張多開
const float YAWN_SEC = 2.8f;
float byeT[MAX_FISH] = {}, byeK = 0.0f;                  // 準備離開的光漸漸亮起來多少；正在畫的這條現在多亮
inline bool goesHome(const Fish &f) { return f.species == SP_DRAGON || isLimitedSpecies(f.species); }      // 不是變老，是時間到了要離開
inline float yawnOpen(int i) { const float q = yawnT[i] / YAWN_SEC; return q <= 0.0f || q >= 1.0f ? 0.0f : min(1.0f, min(q, 1.0f - q) * 4.0f); }
float byeGlow(int i, float t) { const Fish &f = fishes[i]; if (byeT[i] <= 0.0f || f.corpse) return 0.0f; const float a = f.dying ? max(0.0f, 1.0f - f.dyingProgress * 10.0f) : 1.0f; return byeT[i] * a * (0.58f - 0.42f * fastCos(t * 1.7f + i)); }
// 只會把底下的東西照亮，不會蓋住；疊在一起也不會越疊越亮
void IRAM_ATTR glowRect(int x, int y, int w, int h, uint16_t c) {
  if (x < VIEW_X0) { w += x - VIEW_X0; x = VIEW_X0; } if (y < VIEW_Y0) { h += y - VIEW_Y0; y = VIEW_Y0; }
  w = min(w, VIEW_X1 + 1 - x); h = min(h, VIEW_Y1 + 1 - y);
  const uint16_t sc = swap565(c); const int cr = c >> 11, cg = (c >> 5) & 63, cb = c & 31;
  for (; h > 0; h--, y++) { uint16_t *p = canvasBuf + y * SCREEN_W + x; for (int k = 0; k < w; k++, p++) { if (*p == sc) continue; if (!*p) { *p = sc; continue; } const uint16_t o = swap565(*p); *p = swap565((uint16_t)(max(o >> 11, cr) << 11 | max((o >> 5) & 63, cg) << 5 | max(o & 31, cb))); } }
}
uint16_t glowCol(float k) { return canvas.color565((uint8_t)(255 * k), (uint8_t)(206 * k), (uint8_t)(112 * k)); }
// 光暈：先把身體的形狀記在 2x2 的格子上，再一圈一圈往外長，每個點只畫一次
uint32_t glowM[128][4]; int glowOX = 0, glowOY = 0, glowY0 = 127, glowY1 = 0;
void glowBegin(int x, int y) { glowOX = (x & 1) - 8; glowOY = (y & 1) - 8; glowY0 = 127; glowY1 = 0; memset(glowM, 0, sizeof(glowM)); }
void IRAM_ATTR glowAdd(int x, int y, int w, int h) {
  const int a = max(0, (x - glowOX) >> 1), b = min(127, (x + w - 1 - glowOX) >> 1), c = max(3, (y - glowOY) >> 1), d = min(124, (y + h - 1 - glowOY) >> 1);
  if (a > b || c > d) return;
  if (c < glowY0) glowY0 = c; if (d > glowY1) glowY1 = d;
  for (int k = a >> 5; k <= b >> 5; k++) { uint32_t m = 0xFFFFFFFFu; if (k == a >> 5) m &= m << (a & 31); if (k == b >> 5) m &= 0xFFFFFFFFu >> (31 - (b & 31)); for (int r = c; r <= d; r++) glowM[r][k] |= m; }
}
void IRAM_ATTR glowDraw(float k) {
  static const float GLOW_K[3] = {0.78f, 0.42f, 0.20f};  // 由內到外
  if (glowY0 > glowY1) return;
  for (int q = 0; q < 3; q++) {
    const uint16_t c = glowCol(k * GLOW_K[q]); uint32_t up[4] = {}, cur[4], wide[4], wUp[4] = {};
    glowY0--; glowY1++;
    for (int r = glowY0; r <= glowY1; r++) {
      uint32_t *M = glowM[r], *D = glowM[r + 1]; uint32_t dn[4];
      for (int j = 0; j < 4; j++) { cur[j] = M[j]; dn[j] = r < glowY1 ? D[j] : 0; }
      for (int j = 0; j < 4; j++) wide[j] = cur[j] | cur[j] << 1 | cur[j] >> 1 | (j ? cur[j - 1] >> 31 : 0) | (j < 3 ? cur[j + 1] << 31 : 0);
      for (int j = 0; j < 4; j++) {
        uint32_t n = wide[j] | up[j] | dn[j]; if (q == 1) n |= wUp[j] | dn[j] << 1 | dn[j] >> 1 | (j ? dn[j - 1] >> 31 : 0) | (j < 3 ? dn[j + 1] << 31 : 0);      // 中間那圈連斜角一起長，角才是圓的
        M[j] = n; uint32_t e = n & ~cur[j];
        while (e) { const int a = __builtin_ctz(e); const uint32_t z = ~(e >> a); const int len = z ? __builtin_ctz(z) : 32; glowRect(glowOX + (j * 32 + a) * 2, glowOY + r * 2, len * 2, 2, c); if (a + len >= 32) break; e &= 0xFFFFFFFFu << (a + len); }
      }
      for (int j = 0; j < 4; j++) { up[j] = cur[j]; wUp[j] = wide[j]; }
    }
  }
}
float deadK = 0.0f, rollK = 1.0f;                         // 畫死魚用：褪色多少、翻身翻到多扁
bool feedFarewell();
void dropFood() {
  if (feedFarewell()) return;                             // 有誰在等告別：這一下只開始告別，不撒飼料
  for (float &q : unfedT) q = 0.0f;
  int dropped = 0;
  for (int i = 0; i < MAX_FOOD && dropped < 3; i++) {
    if (!foods[i].active) {
      foods[i] = {
        true, false,
        (float)random(VIEW_X0 + 24, VIEW_X1 - 24),
        (float)random(VIEW_Y0 + 3, VIEW_Y0 + 11),
        1.30f, random(0, 62) * 0.1f
      };
      dropped++;
    }
  }

  // 餵食吵醒正在睡覺的魚：喚醒、記下生氣計時、頭上冒出紅色怒筋 💢
  for (int i = 0; i < MAX_FISH; i++) {
    if (fishes[i].active && !fishes[i].dying && !fishes[i].corpse && fishes[i].sleeping) {
      fishes[i].sleeping   = false;
      fishes[i].angryTimer = 1.5f;
      fishes[i].noSleep    = NOSLEEP_SCARED_SEC * (1.0f + random(0, 41) * 0.01f);   // 每條魚不同時間才睡回去
      fishes[i].sleepTimer = fishes[i].noSleep;
      float s = getFishScale(fishes[i]);
      int dir = (fishes[i].turnScale >= 0.0f) ? 1 : -1;
      spawnAngryMark(fishes[i].x + dir * (11.0f * s), fishes[i].y - (13.0f * s));
    }
  }

}

extern uint8_t crabRide;
extern float crabLift;
void spawnBabyCrab() {
  bool fromLeft = (random(0, 2) == 0);
  crab.active         = true;
  crab.dying          = false;
  crab.corpse         = false;
  crab.mode           = CRAB_WALK;
  crabRide = 0; crabLift = 0.0f;
  crab.targetBlade    = -1;
  crab.dyingProgress  = 0.0f;
  crab.age            = 0.0f;
  crab.maxAge         = CRAB_LIFE_MIN_SEC + (random(0, 100) / 100.0f) * (CRAB_LIFE_MAX_SEC - CRAB_LIFE_MIN_SEC);
  crab.x              = fromLeft ? (VIEW_X0 + 22.0f) : (VIEW_X1 - 22.0f);
  crab.vx             = fromLeft ? 0.45f : -0.45f;
  crab.stateTimer     = 2.5f + random(0, 25) * 0.1f;
  crab.trimCooldown   = 5.0f;
  crab.bubbleCooldown = 0.0f;
  crab.animPhase      = 0.0f;
  crab.respawnTimer   = 0.0f;
  dirtyNeedSave       = true;
}

float getCrabPixSize(const Crab &cr) {
  float ageR = constrain(cr.age / cr.maxAge, 0.0f, 1.0f);
  return 0.95f + ((ageR < 0.45f) ? (ageR / 0.45f) : 1.0f) * 0.72f;
}

void spawnCrabFromOutside() {
  bool fromLeft = random(0, 2) == 0;
  spawnBabyCrab();
  crab.mode = CRAB_ENTER;
  crab.x = fromLeft ? (VIEW_X0 - 20.0f) : (VIEW_X1 + 20.0f);
  crab.vx = fromLeft ? 0.72f : -0.72f;
  crab.stateTimer = 0.0f;
}

void initTankJelly() {
  tankJelly.x          = VIEW_X0 + VIEW_W * 0.72f;
  tankJelly.y          = WATER_SURFACE_Y + 46.0f;
  tankJelly.vx         = -0.22f;
  tankJelly.vy         = 0.0f;
  tankJelly.pulsePhase = 0.0f;
  tankJelly.drift = tankJelly.vx; tankJelly.wander = 0.0f;
}

int countTotalPopulation() {
  int c = 0;
  for (int i = 0; i < MAX_FISH; i++) if (fishes[i].active && !fishes[i].corpse) c++;
  for (int i = 0; i < MAX_EGGS; i++) if (eggs[i].active) c++;
  return c;
}
int countAwakeFish() {
  int c = 0;
  for (int i = 0; i < MAX_FISH; i++) if (fishes[i].active && !fishes[i].dying && !fishes[i].corpse && !fishes[i].sleeping) c++;
  return c;
}

// ================= 產卵、魚的遺傳與孵化 =================
bool chooseBalancedGender() {
  int males = 0, females = 0;
  for (int i = 0; i < MAX_FISH; i++) { if (!fishes[i].active || fishes[i].dying || fishes[i].corpse || fishes[i].species == SP_DRAGON) continue; if (fishes[i].isFemale) females++; else males++; }
  for (int i = 0; i < MAX_EGGS; i++) { if (!eggs[i].active || eggs[i].species == SP_DRAGON) continue; if (eggs[i].isFemale) females++; else males++; }
  if (males == 0 && females > 0) return false;
  if (females == 0 && males > 0) return true;
  return (random(0, 2) == 1);
}

// 缸裡（魚和蛋）已經有這個物種了嗎？最多才 5 條，所以每條都要不一樣
bool isSpeciesInTank(uint8_t sp) {
  for (int i = 0; i < MAX_FISH; i++) if (fishes[i].active && !fishes[i].corpse && fishes[i].species == sp) return true;
  for (int i = 0; i < MAX_EGGS; i++) if (eggs[i].active && eggs[i].species == sp) return true;
  return false;
}

void rollOffspring(const Fish &m, const Fish &f, uint8_t &outSp, uint8_t &outVar, RGB &outB, RGB &outS, RGB &outF, bool allowDragon) {
  // ★★★★★ 神話神龍獨立判定（同時最多一條；正式模式 3.5%/顆卵 ≈ 平均一個月一隻）
  bool hasDragon = false;
  for (int i = 0; i < MAX_FISH; i++) if (fishes[i].active && !fishes[i].corpse && fishes[i].species == SP_DRAGON) hasDragon = true;
  for (int i = 0; i < MAX_EGGS; i++) if (eggs[i].active && eggs[i].species == SP_DRAGON) hasDragon = true;
  if (allowDragon && !hasDragon && random(0, 1000) < (DEMO_FAST_MODE ? 100 : 35)) {
    outSp  = SP_DRAGON;
    outVar = random(0, 20) == 0 ? 4 : (uint8_t)random(0, 4);      // 龍蛋每 20 顆才有 1 顆是星空龍
    getSpeciesPalette(outSp, outVar, outB, outS, outF);
    return;
  }

  int roll = random(0, 100);
  bool parentRare = isRareSpecies(m.species) || isRareSpecies(f.species);
  int rareChance = parentRare ? (DEMO_FAST_MODE ? 75 : 55) : (DEMO_FAST_MODE ? 64 : 28);
  outVar = (uint8_t)random(0, 2);

  if (roll < rareChance) {
    int r2 = random(0, 100);
    if (DEMO_FAST_MODE) {
      outSp = (r2 < 50) ? SP_SAKURA : SP_BETTA;
    } else {
      outSp = (r2 < 58) ? SP_SAKURA : SP_BETTA;
    }
    getSpeciesPalette(outSp, outVar, outB, outS, outF);
  } else {
    int r3 = random(0, 100);
    if      (r3 < 35 && !isRareSpecies(m.species)) outSp = m.species;
    else if (r3 < 70 && !isRareSpecies(f.species)) outSp = f.species;
    else                                           outSp = (uint8_t)random(0, 3);
    getSpeciesPalette(outSp, 0, outB, outS, outF);
    outB = inheritVividRGB(outB, outB);                   // 只微調自己的顏色，不混爸媽的，不同魚才不會越來越像
  }
}

// 照原本的機率抽，抽到缸裡已經有的就重抽；一直抽不到才從最普通的開始找一種還沒有的
void decideOffspringTraits(const Fish &m, const Fish &f, uint8_t &outSp, uint8_t &outVar, RGB &outB, RGB &outS, RGB &outF) {
  for (int k = 0; k < 40; k++) {
    rollOffspring(m, f, outSp, outVar, outB, outS, outF, k == 0);
    if (!isSpeciesInTank(outSp)) return;
  }
  for (uint8_t sp = 0; sp <= SP_BETTA; sp++) {
    if (isSpeciesInTank(sp)) continue;
    outSp = sp; outVar = (uint8_t)random(0, 2);
    getSpeciesPalette(outSp, outVar, outB, outS, outF);
    return;
  }
}

void layEgg(float x, float y, bool isFemale, uint8_t sp, uint8_t var, uint16_t gen, RGB b, RGB s, RGB fn, float hatchSec) {
  for (int i = 0; i < MAX_EGGS; i++) {
    if (!eggs[i].active) {
      eggs[i] = {
        true, isFemale, sp, var, gen,
        constrain(x, (float)(VIEW_X0 + 22), (float)(VIEW_X1 - 22)),
        constrain(y, WATER_SURFACE_Y + 18.0f, (float)(VIEW_Y1 - 14)),
        (float)(VIEW_Y1 - random(11, 22)),
        0.0f, hatchSec + (sp == SP_DRAGON && dgVar(var) == 4 ? STAR_SWAP_SEC + eggDisguiseSec() : 0.0f), b, s, fn
      };
      dirtyNeedSave = true;
      return;
    }
  }
}
// ================= 出場動畫：螃蟹從石洞裡抱出最初的兩顆蛋 =================
uint8_t crabEggs   = 0;      // 手上還有幾顆蛋
float   crabEggPut = 0.0f;   // 正在放下的進度（0 = 還沒開始；負的 = 還在掏蛋，剩幾秒）
const float CRAB_GRAB_X   = VIEW_X1 - 41.0f;    // 掏蛋時站的位置：右半邊身體被洞口的岩石擋住
const float CRAB_GRAB_SEC = 3.3f;      // 掏兩顆蛋要多久
float   crabEggDir = 1.0f;   // 進場方向
int     crabSolo   = -1;     // 只拿一顆蛋時是第幾格（節日魚的蛋）；-1 = 開局的兩顆
const float CRAB_SOLO_SEC = 2.1f;      // 掏一顆蛋要多久
float getStarterEggX(int i) { return VIEW_X0 + VIEW_W * (i == 0 ? 0.36f : 0.60f); }

void spawnStarterEggs() {
  RGB b1, s1, f1, b2, s2, f2;
  getSpeciesPalette(SP_CLOWN, 0, b1, s1, f1);
  getSpeciesPalette(SP_TETRA, 0, b2, s2, f2);             // 神龍不生育，開局要兩條能繁殖的魚
  layEgg(getStarterEggX(0), VIEW_Y1 - 16, false, SP_CLOWN, 0, 1, b1, s1, f1, STARTER_HATCH_SEC);
  layEgg(getStarterEggX(1), VIEW_Y1 - 14, true,  SP_TETRA, 0, 1, b2, s2, f2, STARTER_HATCH_SEC + 1.5f);
}

// 螃蟹半個身體在石洞裡：開始掏蛋，掏完就走出來（呼叫前魚缸必須沒有蛋，蛋固定在第 0、1 格）
bool eggTap = false;                     // 剛重置：等使用者點一下，螃蟹才去拿蛋
void beginEggDelivery() {
  crabSolo = -1;
  spawnStarterEggs();
  crab.mode   = CRAB_DELIVER_EGGS;
  crab.targetBlade = -1;
  crabEggDir  = -1.0f;                    // 洞口朝左
  crab.x      = CRAB_GRAB_X;
  crab.vx     = crabEggDir * 0.62f;
  crabEggs    = 2;
  crabEggPut  = -CRAB_GRAB_SEC;
  updateEggDelivery(0.0f, 0.0f);   // 馬上把蛋移到手上，不會先在缸底閃一下
}

bool hatchEgg(int idx) { // 回傳是否真的孵出來（魚位滿時會失敗）
  Egg &e = eggs[idx];
  for (int i = 0; i < MAX_FISH; i++) {
    if (!fishes[i].active) {
      Fish &f = fishes[i];
      f.active        = true;
      f.isFemale      = e.isFemale;
      f.dying         = false;
      f.sleeping      = false;
      f.corpse        = false;
      f.species       = e.species;
      f.variant       = e.variant;
      f.dyingProgress = 0.0f;
      f.age           = 0.0f;
      float lifeMin = (e.species == SP_DRAGON) ? DRAGON_LIFE_MIN_SEC : LIFE_MIN_SEC;
      float lifeMax = (e.species == SP_DRAGON) ? DRAGON_LIFE_MAX_SEC : LIFE_MAX_SEC;
      f.maxAge      = lifeMin + (random(0, 100) / 100.0f) * (lifeMax - lifeMin);
      f.mateCooldown  = 0.0f;
      f.fullness      = 72.0f;
      f.sleepTimer    = DEMO_FAST_MODE
                          ? (AWAKE_MIN_SEC + (random(0, 100) / 100.0f) * (AWAKE_MAX_SEC - AWAKE_MIN_SEC))
                          : (float)random(300, (int)AWAKE_MAX_SEC);
      f.zzzCooldown   = 0.0f;
      f.angryTimer    = 0.0f;
      f.noSleep       = NOSLEEP_BORN_SEC;
      f.generation    = e.generation;
      f.body          = e.body;
      f.stripe        = e.stripe;
      f.fin           = e.fin;
      f.x             = e.x;
      f.y             = e.y;
      f.baseY         = constrain(VIEW_Y0 + VIEW_H * (0.38f + random(0, 32) * 0.01f), WATER_SURFACE_Y + 26.0f, (float)(VIEW_Y1 - 48));
      f.vx            = (random(0, 2) == 0 ? 1.0f : -1.0f) * (0.78f + random(0, 4) * 0.08f);
      f.targetVx      = f.vx;
      f.turnScale     = (f.vx >= 0.0f) ? 1.0f : -1.0f;
      for (int k = 0; k < 8; k++) f.spine[k] = f.turnScale;
      f.bobAmp        = 6.0f + random(0, 5);
      f.bobSpeed      = 0.036f + random(0, 18) * 0.001f;
      f.phase         = random(0, 62) * 0.1f;
      f.tailPhase     = 0.0f;
      f.vy = 0.0f; f.pitch = 0.0f; f.effort = 0.9f;
      f.depthGoal = f.baseY; f.baseY = e.y - 3.0f; f.climb = 0.34f; f.roamTimer = 4.0f; f.vx *= 0.12f;   // 從蛋的位置慢慢往上游，不是瞬間跳上去
      f.bobAmp *= 0.6f;
      fishBirth[i] = BIRTH_SEC;
      if (e.species == SP_DRAGON) { dgFresh = true; dgVoidT = 0.0f; }
      hatchShells[idx] = {true, isRareSpecies(e.species), e.x, e.y, 0.0f, getEggRGB(e, millis() * 0.001f)};
      if (isRareSpecies(e.species)) {
        RGB col = getEggRGB(e, millis() * 0.001f);
        for (int k = 0; k < 8; k++) spawnSparkleVel(e.x, e.y - 2, fastCos(k * 0.785f) * 0.55f, fastSin(k * 0.785f) * 0.55f - 0.2f, col, 2, 34.0f, e.species == SP_ICE);
      }
      e.active = false;
      dirtyNeedSave = true;
      return true;
    }
  }
  return false;
}

// ================= 存檔與讀檔 =================
// 這個節日的蛋拿過了沒：高 8 位元是哪個節日，其餘是拿的那天（1970 年起第幾天）。0 = 沒拿過
uint32_t holTaken = 0, holSaved = 0;
// 被裂縫踢出來的魚，身上帶著星空一小時
const float FSKIN_SEC = 3600.0f;
float    fishSkinT[MAX_FISH] = {};
void saveProgress() {
  SaveState st;
  st.magic = SAVE_MAGIC;
  for (int i = 0; i < MAX_FISH; i++) {
    st.fishes[i] = {
      (uint8_t)fishes[i].active, (uint8_t)fishes[i].isFemale,
      (uint8_t)(fishes[i].corpse ? 2 : (fishes[i].dying ? 1 : 0)),
      fishes[i].species, fishes[i].variant, fishes[i].generation,
      fishes[i].age, fishes[i].maxAge, fishes[i].mateCooldown, fishes[i].fullness,
      fishes[i].body, fishes[i].stripe, fishes[i].fin
    };
  }
  for (int i = 0; i < MAX_EGGS; i++) {
    st.eggs[i] = {
      (uint8_t)eggs[i].active, (uint8_t)eggs[i].isFemale, eggs[i].species, eggs[i].variant,
      eggs[i].generation, isEggHeld(i) ? getStarterEggX(i) : eggs[i].x, isEggHeld(i) ? eggs[i].targetY : eggs[i].y, eggs[i].targetY, eggs[i].timer, eggs[i].hatchTime,
      eggs[i].body, eggs[i].stripe, eggs[i].fin
    };
  }
  st.crab = {(uint8_t)crab.active, (uint8_t)crab.dying, crab.age, crab.maxAge, crab.x};

  prefs.begin("fish_eco", false);
  prefs.putBytes("state", &st, sizeof(st));
  { static uint32_t was = 0xFFFFFFFF; const uint32_t v = (uint32_t)dgVoidT; if (v != was) { prefs.putUInt("void", v); was = v; } }      // 黑洞形態還剩幾秒
  { static uint16_t was[MAX_FISH]; static bool first = true; uint16_t v[MAX_FISH]; for (int i = 0; i < MAX_FISH; i++) v[i] = fishes[i].active ? (uint16_t)fishSkinT[i] : 0; if (first || memcmp(v, was, sizeof(v))) { prefs.putBytes("fskin", v, sizeof(v)); memcpy(was, v, sizeof(v)); first = false; } }      // 每條魚的星空外觀還剩幾秒
  { static bool was = false, first = true; if (first || eggTap != was) { prefs.putUInt("eggtap", eggTap); was = eggTap; first = false; } }
  { uint16_t v[MAX_FISH]; for (int i = 0; i < MAX_FISH; i++) v[i] = fishes[i].active ? (uint16_t)min(65535.0f, unfedT[i] * 0.5f) : 0; prefs.putBytes("unfed", v, sizeof(v)); }      // 多久沒餵，2 秒一格
  if (holTaken != holSaved) { prefs.putUInt("holiday", holTaken); holSaved = holTaken; }
  prefs.end();
  lastSaveMs = millis();
  dirtyNeedSave = false;
}

bool loadProgress() {
  SaveState st;
  prefs.begin("fish_eco", true);
  size_t len = prefs.getBytes("state", &st, sizeof(st));
  holTaken = holSaved = prefs.getUInt("holiday", 0);
  eggTap = prefs.getUInt("eggtap", 0);
  dgVoidT = min((uint32_t)3600, prefs.getUInt("void", 0));
  { uint16_t v[MAX_FISH] = {}; if (prefs.getBytes("fskin", v, sizeof(v)) != sizeof(v)) memset(v, 0, sizeof(v)); for (int i = 0; i < MAX_FISH; i++) fishSkinT[i] = min((int)FSKIN_SEC - 2, (int)v[i]); }
  { uint16_t v[MAX_FISH] = {}; if (prefs.getBytes("unfed", v, sizeof(v)) != sizeof(v)) memset(v, 0, sizeof(v)); for (int i = 0; i < MAX_FISH; i++) unfedT[i] = v[i] * 2.0f; }
  prefs.end();
  if (len != sizeof(st) || st.magic != SAVE_MAGIC) return false;

  int aliveCount = 0;
  for (int i = 0; i < MAX_FISH; i++) {
    FishSave &fs = st.fishes[i];
    fishes[i].active        = (fs.active != 0);
    fishes[i].isFemale      = (fs.isFemale != 0);
    fishes[i].dying         = (fs.dying == 1);
    fishes[i].corpse        = (fs.dying == 2);
    fishes[i].sleeping      = false;
    fishes[i].species       = (fs.species > SP_LAST_SAVED) ? (uint8_t)SP_CLOWN : fs.species;
    fishes[i].variant       = dgVar(fs.variant);
    fishes[i].dyingProgress = 0.0f;
    fishes[i].generation    = fs.generation;
    fishes[i].age           = max(0.0f, fs.age);
    fishes[i].maxAge        = max(30.0f, fs.maxAge);
    fishes[i].mateCooldown  = max(0.0f, fs.mateCooldown);
    fishes[i].fullness      = constrain(fs.fullness, 0.0f, 100.0f);
    fishes[i].sleepTimer    = DEMO_FAST_MODE
                                ? (AWAKE_MIN_SEC + random(0, 15))
                                : (float)random(300, (int)AWAKE_MAX_SEC);
    sinkT[i] = fishes[i].corpse && (fs.species != SP_ICE || unfedT[i] >= STARVE_SEC) ? 9.0f : -1.0f;
    if (fishes[i].corpse) fishes[i].sleepTimer = 1.5f;  // 屍體：沉到底後再躺一下
    fishes[i].zzzCooldown   = 0.0f;
    fishes[i].angryTimer    = 0.0f;
    fishes[i].noSleep       = max(0.0f, NOSLEEP_BORN_SEC - fishes[i].age);
    fishes[i].body          = fs.body;
    fishes[i].stripe        = fs.stripe;
    fishes[i].fin           = fs.fin;
    fishes[i].x             = random(VIEW_X0 + 34, VIEW_X1 - 34);
    fishes[i].baseY         = constrain(VIEW_Y0 + VIEW_H * (0.38f + random(0, 32) * 0.01f), WATER_SURFACE_Y + 26.0f, (float)(VIEW_Y1 - 48));
    fishes[i].y             = fishes[i].baseY;
    fishes[i].vx            = (random(0, 2) ? 1.0f : -1.0f) * 0.85f;
    fishes[i].targetVx      = fishes[i].vx;
    fishes[i].turnScale     = (fishes[i].vx >= 0.0f) ? 1.0f : -1.0f;
    for (int k = 0; k < 8; k++) fishes[i].spine[k] = fishes[i].turnScale;
    fishes[i].bobAmp        = 6.5f + random(0, 5);
    fishes[i].bobSpeed      = 0.038f;
    fishes[i].phase         = i * 1.4f;
    fishes[i].tailPhase     = 0.0f;
    fishes[i].vy = 0.0f; fishes[i].pitch = 0.0f; fishes[i].effort = 0.5f; fishes[i].depthGoal = fishes[i].baseY;
    if (fishes[i].active) aliveCount++;
  }
  for (int i = 0; i < MAX_EGGS; i++) {
    EggSave &es = st.eggs[i];
    eggs[i] = {
      (es.active != 0), (es.isFemale != 0), (uint8_t)(es.species > SP_LAST_SAVED ? SP_CLOWN : es.species), dgVar(es.variant),
      es.generation,
      constrain(es.x, (float)(VIEW_X0 + 22), (float)(VIEW_X1 - 22)),
      constrain(es.y, WATER_SURFACE_Y + 18.0f, (float)(VIEW_Y1 - 12)),
      constrain(es.targetY, (float)(VIEW_Y1 - 24), (float)(VIEW_Y1 - 10)),
      es.timer, max(2.0f, es.hatchTime),
      es.body, es.stripe, es.fin
    };
    if (eggs[i].active) aliveCount++;
  }
  auto retire = [&](uint8_t &sp, uint8_t &var, RGB &b, RGB &s, RGB &f) {      // 舊存檔裡的極光魚：換成缸裡還沒有的普通魚
    if (sp != SP_RETIRED) return;
    uint8_t to = SP_BETTA; while (to > 0 && isSpeciesInTank(to)) to--;
    sp = to; var &= 1; getSpeciesPalette(sp, var, b, s, f); dirtyNeedSave = true;
  };
  for (int i = 0; i < MAX_FISH; i++) retire(fishes[i].species, fishes[i].variant, fishes[i].body, fishes[i].stripe, fishes[i].fin);
  for (int i = 0; i < MAX_EGGS; i++) retire(eggs[i].species, eggs[i].variant, eggs[i].body, eggs[i].stripe, eggs[i].fin);

  crab.active         = (st.crab.active != 0);
  crab.dying          = (st.crab.dying != 0);
  crab.corpse         = false;
  crab.mode           = CRAB_WALK;
  crab.targetBlade    = -1;
  crab.dyingProgress  = 0.0f;
  crab.age            = max(0.0f, st.crab.age);
  crab.maxAge         = max(30.0f, st.crab.maxAge);
  crab.x              = constrain(st.crab.x, (float)(VIEW_X0 + 20), (float)(VIEW_X1 - 20));
  crab.vx             = 0.45f;
  crab.stateTimer     = 3.0f;
  crab.trimCooldown   = 5.0f;
  crab.bubbleCooldown = 0.0f;
  crab.animPhase      = 0.0f;
  crab.respawnTimer   = 0.0f;
  corpseCrab.active   = false;
  corpseCrab.corpse   = true;
  if (!crab.active) spawnBabyCrab();

  return (aliveCount > 0);
}

void resetEcosystem() {
  resetGuests();
  holTaken = 0;                                           // 整缸重來，這個節日可以再拿一次
  mating.active = false;
  dragonFarewellDelay = -1.0f;
  corpseCrab.active = false;
  for (int i = 0; i < MAX_FISH; i++)     fishes[i].active     = false;
  for (int i = 0; i < MAX_EGGS; i++)     eggs[i].active       = false;
  for (int i = 0; i < MAX_FOOD; i++)     foods[i].active      = false;
  for (int i = 0; i < MAX_HEARTS; i++)   hearts[i].active     = false;
  for (int i = 0; i < MAX_RIPPLES; i++)  ripples[i].active    = false;
  for (int i = 0; i < MAX_SPARKLES; i++) sparkles[i].active   = false;
  for (int i = 0; i < MAX_CLOUDS; i++)   clouds[i].active     = false;
  for (int i = 0; i < MAX_ZZZ; i++)        zzzs[i].active       = false;
  for (int i = 0; i < MAX_ANGRY; i++)      angryMarks[i].active = false;
  for (int i = 0; i < MAX_TRIMLEAF; i++)   trimLeaves[i].active = false;

  spawnBabyCrab();
  eggTap = true; crabEggs = 0; crabSolo = -1;             // 蛋等使用者點一下才拿
  for (int i = 0; i < MAX_FW_ROCKETS; i++) fwRockets[i].active  = false;
  for (int i = 0; i < MAX_FW_SPARKS; i++)  fwSparks[i].active   = false;
  fwSpawnTimer = 0.0f;
  nyeLastSec   = -1;
  nyePulse     = 0.0f;
  initTankJelly();
  saveProgress();

  for (int i = 0; i < 2; i++) {
    tft.fillRect(VIEW_X0, VIEW_Y0, VIEW_W, VIEW_H, tft.color565(0, 75, 110));
    delay(150);
    tft.fillScreen(TFT_BLACK);
    delay(150);
  }
  presentFull = true; // 剛剛直接畫過螢幕，下一張要整張重送
}

void initEnvironment() {
  struct Preset { float xRatio, hRatio, w, lean, sway; uint8_t style; bool back; };
  Preset ps[NUM_BLADES] = {
    {0.08f, 0.34f, 6.0f,  -8.0f, 8.0f, 0, true},
    {0.18f, 0.28f, 5.5f,   7.0f, 7.0f, 0, true},
    {0.44f, 0.24f, 5.0f,  -6.0f, 6.5f, 0, true},
    {0.97f, 0.31f, 5.5f,  -7.0f, 7.5f, 0, true},
    {0.92f, 0.35f, 6.0f,   8.0f, 8.5f, 0, true},
    {0.14f, 0.29f, 5.5f,   5.0f, 9.0f, 0, false},
    {0.27f, 0.25f, 4.5f,   4.0f, 6.5f, 1, false},
    {0.38f, 0.20f, 4.8f,  -5.0f, 5.5f, 0, false},
    {0.62f, 0.23f, 4.8f,   6.0f, 6.0f, 0, false},
    {0.55f, 0.27f, 4.5f,  -4.0f, 7.0f, 1, false},   // 避開石洞的洞口
    {0.86f, 0.30f, 5.5f,  -6.0f, 9.0f, 0, false}
  };

  for (int i = 0; i < NUM_BLADES; i++) {
    float initH = VIEW_H * ps[i].hRatio;
    blades[i].baseX       = VIEW_X0 + VIEW_W * ps[i].xRatio;
    blades[i].height      = initH;
    blades[i].minHeight   = initH * 0.72f;
    blades[i].trimHeight  = min(VIEW_H * 0.48f, initH + 28.0f);
    blades[i].maxHeight   = blades[i].trimHeight + 16.0f;
    blades[i].baseWidth   = ps[i].w;
    blades[i].lean        = ps[i].lean;
    blades[i].swayAmp     = ps[i].sway;
    blades[i].phase       = i * 0.85f;
    blades[i].grabBend    = 0.0f;
    blades[i].style       = ps[i].style;
    blades[i].isBackLayer = ps[i].back;
    if (ps[i].back) {
      blades[i].colDark  = canvas.color565(6,  65, 48);
      blades[i].colMain  = canvas.color565(12, 112, 74);
      blades[i].colLight = canvas.color565(28, 152, 96);
    } else {
      blades[i].colDark  = canvas.color565(14, 115, 58);
      blades[i].colMain  = canvas.color565(34, 185, 86);
      blades[i].colLight = canvas.color565(105, 235, 118);
    }
  }

  for (int i = 0; i < NUM_BUBBLES; i++) {
    bubbles[i] = {
      (float)random(VIEW_X0 + 16, VIEW_X1 - 16),
      (float)random((int)WATER_SURFACE_Y + 10, VIEW_Y1 - 4),
      0.55f + random(0, 10) * 0.08f, 2.0f + (i % 3), i * 0.9f, false
    };
  }
  for (int i = 0; i < MAX_FOOD; i++)     foods[i].active      = false;
  for (int i = 0; i < MAX_HEARTS; i++)   hearts[i].active     = false;
  for (int i = 0; i < MAX_RIPPLES; i++)  ripples[i].active    = false;
  for (int i = 0; i < MAX_SPARKLES; i++) sparkles[i].active   = false;
  for (int i = 0; i < MAX_CLOUDS; i++)   clouds[i].active     = false;
  for (int i = 0; i < MAX_ZZZ; i++)        zzzs[i].active       = false;
  for (int i = 0; i < MAX_ANGRY; i++)      angryMarks[i].active = false;
  for (int i = 0; i < MAX_TRIMLEAF; i++)   trimLeaves[i].active = false;
  initTankJelly();
}

// ================= 純淨波光水平面（無假框線、無底部假水面，全靠魚群 Z 軸景深！） =================
const Fish *tornadoDragon();
float waterCurl = 0.0f, waterCurlV = 0.0f, waterCurlX = 120.0f;      // 水面被捲起來多少（0 = 平的）、變化速度、漩渦中心
const float CURL_R = 46.0f, CURL_UP = min(15.0f, WATER_SURFACE_Y - VIEW_Y0 - 5.0f), CURL_DIP = 21.0f;
inline bool  waterCurled() { return fabsf(waterCurl) > 0.015f; }
// 離漩渦中心 d 的地方水面要往下移多少（負的是隆起）
float curlDrop(float d) {
  const float u = fabsf(d) / CURL_R; if (u > 4.0f) return 0.0f;
  if (u >= 1.0f) { const float k = (u - 1.0f) * 2.1f; return -CURL_UP * waterCurl / (1.0f + k * k); }
  const float e = 1.0f - u * u; return (CURL_DIP + CURL_UP) * waterCurl * e * (0.55f + 0.45f * e) - CURL_UP * waterCurl;
}
inline float getWaveY(float x, float t) {
  return WATER_SURFACE_Y + (waterCurled() ? curlDrop(x - waterCurlX) : 0.0f)
         + fastSin(t * 1.6f + x * 0.040f) * 2.0f
         + fastSin(t * 2.7f - x * 0.072f) * 0.9f
         + fastCos(t * 0.9f + x * 0.020f) * 1.0f;
}

// 水面上往中心旋進去的水流；front = 靠近我們的那半圈
void drawWaterWhirl(float t, bool front) {
  const float A = min(1.0f, fabsf(waterCurl) * 1.2f); if (A < 0.08f) return;
  static const float RR[5] = {1.28f, 0.98f, 0.72f, 0.46f, 0.22f};      // 一圈圈越往中間越低、越小
  for (int k = 0; k < 5; k++) {
    const float r = CURL_R * RR[k], y0 = WATER_SURFACE_Y + curlDrop(r) + 1.0f, sp = t * (5.0f + k * 1.2f) + k * 1.3f; int px = 0, py = 0;
    for (int j = 0; j <= 14; j++) {
      const float a = j * 0.2244f + (front ? 0.0f : 3.1415927f), m = A * (front ? 1.0f : 0.62f) * (0.38f + 0.62f * max(0.0f, fastSin(a * 2.0f - sp))) * (k ? 1.0f : 0.55f); const int x = (int)(waterCurlX + fastCos(a) * r), y = max(VIEW_Y0 + 1, (int)(y0 + fastSin(a) * r * 0.17f));
      if (j) { cvLine(px, py, x, y, canvas.color565((uint8_t)(160 * m), (uint8_t)(232 * m), (uint8_t)(255 * m))); if (front) cvLine(px, py + 1, x, y + 1, canvas.color565((uint8_t)(24 * m), (uint8_t)(100 * m), (uint8_t)(150 * m))); }
      px = x; py = y;
    }
  }
}
void drawCleanWaterSurface(float t) {
  int prevX = VIEW_X0;
  q16 w1 = qAng(t * 1.6f), w2 = qAng(t * 2.7f), w3 = qAng(t * 0.9f);
  auto wave = [&](int x) {                                 // 和 getWaveY 一樣，三個相位先算好
    const q16 y = q16(WATER_SURFACE_Y) + fastSin(w1 + x * q16(0.040f)) * 2 + fastSin(w2 - x * q16(0.072f)) * q16(0.9f) + fastCos(w3 + x * q16(0.020f));
    return waterCurled() ? y + q16(curlDrop(x - waterCurlX)) : y;
  };
  q16 prevYf = wave(VIEW_X0);
  int prevY = (int)prevYf;

  for (int x = VIEW_X0 + 3; x <= VIEW_X1; x += 3) {
    q16 curYf = wave(x);
    int curY = (int)curYf;
    q16 slope = (curYf - prevYf) * 0.33f;
    q16 glint = constrain(0.48f + (WATER_SURFACE_Y - curYf) * 0.15f - slope * 0.30f, 0.18f, 0.95f);

    uint16_t topCol = canvas.color565((uint8_t)(160 * glint), (uint8_t)(232 * glint), (uint8_t)(255 * glint));
    uint16_t midCol = canvas.color565((uint8_t)(20 * glint),  (uint8_t)(90 * glint),  (uint8_t)(130 * glint));

    cvLine(prevX, prevY,     x, curY,     topCol);
    cvLine(prevX, prevY + 1, x, curY + 1, midCol);
    prevX = x; prevY = curY; prevYf = curYf;
  }

  drawWaterWhirl(t, false); if (!tornadoDragon()) drawWaterWhirl(t, true);
  for (int i = 0; i < MAX_RIPPLES; i++) {
    if (!ripples[i].active) continue;
    q16 alpha = 1.0f - (ripples[i].radius / ripples[i].maxRadius);
    uint16_t rCol = canvas.color565((uint8_t)(190 * alpha), (uint8_t)(242 * alpha), (uint8_t)(255 * alpha));
    int ry = (int)getWaveY(ripples[i].x, t);
    canvas.drawEllipse((int)ripples[i].x, ry + 1, (int)ripples[i].radius, 2, rCol);
  }
}

void drawGrassBlade(const GrassBlade &g, float t) {
  const q16 gh = g.height, gx = g.baseX, amp = g.swayAmp, lean = g.lean + g.grabBend, ph = qAng(t * (g.style == 0 ? 1.55f : 1.65f) + g.phase), hw0 = g.baseWidth * 0.5f;
  if (g.style == 0) {
    int steps = max(10, (int)(g.height * 0.34f));
    q16 invSteps = q16(1) / steps;
    int   below = VIEW_Y1 + 1;                       // 下一段的頂端；每段都接到這裡，中間不會露出橫線
    for (int s = 0; s <= steps; s++) {
      q16 r = s * invSteps, r2 = r * r;
      q16 bend = (lean + fastSin(ph + r * 2.4f) * amp) * r2;
      q16 cx = gx + bend;
      int cy = (int)(VIEW_Y1 - gh * r);

      q16 halfW = hw0 * (1.0f - r * 0.86f);
      int w = max(1, (int)(halfW * 2.0f + 0.5f));
      int x0 = (int)(cx - halfW);

      int h = max(1, below - cy);
      below = cy;
      cvFillRect(x0, cy, w, h, g.colMain);
      if (w >= 3) {
        cvVLine(x0, cy, h, g.colDark);
        cvVLine(x0 + w - 1, cy, h, g.colLight);
      } else if (r > 0.72f) {
        cvVLine(x0, cy, h, g.colLight);
      }
    }
  } else {
    const int segs = 10;
    q16 prevX = g.baseX, prevY = (q16)VIEW_Y1;
    for (int s = 1; s <= segs; s++) {
      q16 r = s * 0.1f;
      q16 bend = (lean + fastSin(ph + r * 2.2f) * amp) * (r * r);
      q16 cx = gx + bend, cy = VIEW_Y1 - gh * r;

      cvLine((int)prevX, (int)prevY, (int)cx, (int)cy, g.colDark);
      cvLine((int)prevX + 1, (int)prevY, (int)cx + 1, (int)cy, g.colMain);

      if (s >= 2 && s < segs && (s % 2 == 0)) {
        q16 leafLen = 11.0f - r * 5.0f;
        for (int side = -1; side <= 1; side += 2) {
          int tipX = (int)(cx + side * leafLen), tipY = (int)(cy - leafLen * 0.65f);
          int midX = (int)((cx + tipX) * 0.5f), midY = (int)((cy + tipY) * 0.5f);
          canvas.fillTriangle((int)cx, (int)cy, tipX, tipY, midX, midY - 3, g.colLight);
          canvas.fillTriangle((int)cx, (int)cy, tipX, tipY, midX, midY + 3, g.colMain);
        }
      }
      prevX = cx; prevY = cy;
    }
    canvas.fillTriangle((int)prevX, (int)prevY, (int)(prevX - 4), (int)(prevY - 5), (int)prevX, (int)(prevY - 2), g.colLight);
    canvas.fillTriangle((int)prevX, (int)prevY, (int)(prevX + 4), (int)(prevY - 5), (int)prevX, (int)(prevY - 2), g.colLight);
  }
}

// ================= 華麗多星旋轉光環 / 精巧拉絲飄雲 / 雪花 / 電弧 =================
void drawDiamondStar(int cx, int cy, int r, uint16_t coreCol, uint16_t glowCol) {
  if (r <= 1) { giPixel(cx, cy, coreCol); return; }
  cvHLine(cx - r, cy, r * 2 + 1, glowCol);
  cvVLine(cx, cy - r, r * 2 + 1, glowCol);
  if (r >= 3) {
    int r2 = r / 2;
    cvFillRect(cx - r2, cy - r2, r2 * 2 + 1, r2 * 2 + 1, glowCol);
    cvHLine(cx - r2, cy, r2 * 2 + 1, coreCol);
    cvVLine(cx, cy - r2, r2 * 2 + 1, coreCol);
  }
  giPixel(cx, cy, TFT_WHITE);
}

void drawSnowflake(int cx, int cy, int r, uint16_t col) {
  if (r <= 1) { giPixel(cx, cy, TFT_WHITE); return; }
  cvHLine(cx - r, cy, r * 2 + 1, col);
  cvVLine(cx, cy - r, r * 2 + 1, col);
  int d = max(1, (int)(r * 0.7f));
  cvLine(cx - d, cy - d, cx + d, cy + d, col);
  cvLine(cx - d, cy + d, cx + d, cy - d, col);
  giPixel(cx, cy, TFT_WHITE);
}

void drawEnergyArc(int x0, int y0, int x2, int y2, uint16_t outerCol, uint16_t coreCol) {
  int mx = (x0 + x2) / 2 + random(-5, 6);
  int my = (y0 + y2) / 2 + random(-5, 6);
  canvas.drawLine(x0, y0, mx, my, outerCol);
  canvas.drawLine(mx, my, x2, y2, outerCol);
  canvas.drawLine(x0, y0 - 1, mx, my - 1, coreCol);
  canvas.drawLine(mx, my - 1, x2, y2 - 1, coreCol);
}

void drawSingleWispyCloud(int cx, int cy, float sc, RGB shade, RGB body, RGB top, float alpha, bool flip) {
  if (sc < 0.16f || alpha < 0.08f) return;
  int dir = flip ? -1 : 1;
  uint16_t cShade = canvas.color565((uint8_t)(shade.r * alpha * 0.65f), (uint8_t)(shade.g * alpha * 0.65f), (uint8_t)(shade.b * alpha * 0.65f));
  uint16_t cBody  = canvas.color565((uint8_t)(body.r  * alpha * 0.85f), (uint8_t)(body.g  * alpha * 0.85f), (uint8_t)(body.b  * alpha * 0.85f));
  uint16_t cTop   = canvas.color565((uint8_t)(top.r   * alpha),         (uint8_t)(top.g   * alpha),         (uint8_t)(top.b   * alpha));

  int baseHalfW = max(2, (int)(11.0f * sc));
  cvHLine(cx - baseHalfW, cy, baseHalfW * 2, cShade);
  int midW = max(2, (int)(baseHalfW * 0.68f));
  cvHLine(cx - midW, cy, midW * 2, cBody);
  int tailShift = dir * (int)(2.5f * sc);
  int tailW = max(1, (int)(baseHalfW * 0.48f));
  cvHLine(cx + tailShift - tailW, cy + 1, tailW * 2, cShade);

  int h1x = cx - dir * (int)(2.5f * sc), h1w = max(2, (int)(6.0f * sc));
  cvHLine(h1x - h1w, cy - 1, h1w * 2, cBody);
  if (sc >= 0.42f) { int h1w2 = max(1, (int)(3.8f * sc)); cvHLine(h1x - h1w2, cy - 2, h1w2 * 2, cTop); }
  if (sc >= 0.72f) { int h1w3 = max(1, (int)(2.0f * sc)); cvHLine(h1x - h1w3, cy - 3, h1w3 * 2, cTop); }

  int h2x = cx + dir * (int)(3.8f * sc), h2w = max(1, (int)(3.8f * sc));
  cvHLine(h2x - h2w, cy - 1, h2w * 2, cBody);
  if (sc >= 0.56f) { int h2w2 = max(1, (int)(2.0f * sc)); cvHLine(h2x - h2w2, cy - 2, h2w2 * 2, cTop); }

  if (sc >= 0.62f) { int wx = cx + dir * (baseHalfW + 2), ww = max(1, (int)(1.8f * sc)); cvHLine(wx - ww, cy, ww * 2, cShade); }
}

void drawWispyClouds() {
  for (int i = 0; i < MAX_CLOUDS; i++) {
    if (!clouds[i].active) continue;
    float frac = 1.0f - (clouds[i].life / clouds[i].maxLife);
    float sc = fastSin(frac * 3.14159f);
    drawSingleWispyCloud((int)clouds[i].x, (int)clouds[i].y, sc, clouds[i].shade, clouds[i].body, clouds[i].top, sc * 0.92f, clouds[i].flip);
  }
}

void drawStarRing3D(float fx, float fy, float s, float t, float phase, float tilt, float speed,
                    int dots, RGB c1, RGB c2, bool rainbow, bool layerFront) {
  const q16 S = s;
  q16 rx = 31.0f * S, ry = 11.5f * S;
  q16 cosT = fastCos(q16(tilt)), sinT = fastSin(q16(tilt));
  const q16 a0 = qAng(t * speed + phase), stepA = 6.2831853f / dots, tw = qAng(t * 6.5f), X = fx, Y = fy;
  const int hue0 = (int)(t * 88.0f) % 360;
  for (int i = 0; i < dots; i++) {
    q16 ang = a0 + i * stepA;
    q16 z = fastSin(ang);
    if ((z >= 0.0f) != layerFront) continue;
    q16 lx = fastCos(ang) * rx, ly = z * ry;
    int px = (int)(X + lx * cosT - ly * sinT);
    int py = (int)(Y + lx * sinT + ly * cosT);

    RGB c = rainbow ? hsvToRgb(q16(hue0 + i * 360 / dots), q16(0.85f), q16(1)) : ((i % 2 == 0) ? c1 : c2);
    q16 df = layerFront ? 1.0f : 0.48f;
    uint16_t gc = canvas.color565((uint8_t)(c.r * df), (uint8_t)(c.g * df), (uint8_t)(c.b * df));
    uint16_t cc = canvas.color565((uint8_t)(min(255, c.r + 75) * df), (uint8_t)(min(255, c.g + 75) * df), (uint8_t)(min(255, c.b + 75) * df));

    if (i % 4 == 0) {
      int sr = layerFront ? max(2, (int)((3.2f + fastSin(tw + i) ) * S)) : 2;
      drawDiamondStar(px, py, sr, cc, gc);
    } else {
      cvFillRect(px, py, layerFront ? 2 : 1, layerFront ? 2 : 1, gc);
    }
  }
}

// ================= ★★★★★ 神話・寶石神龍（金／白／紅／藍） =================
// 色票順序：外框, 暗面, 主色, 亮面, 腹部, 鬃鰭, 鬃鰭2/口, 角爪
const RGB DRAGON_PAL[5][8] = {
  {{96,40,4},  {222,128,8},  {255,196,24}, {255,238,130},{255,250,214},{255,96,28},  {214,34,34},  {255,224,150}}, // 金
  {{70,92,140},{170,198,235},{232,240,255},{255,255,255},{255,236,246},{140,215,255},{235,90,160}, {255,224,150}}, // 白
  {{70,0,18},  {160,8,40},   {232,26,58},  {255,130,150},{255,214,190},{255,190,30}, {120,0,30},   {255,232,160}}, // 紅
  {{6,18,82},  {20,62,180},  {34,118,255}, {140,212,255},{214,246,255},{60,232,240}, {150,70,230}, {235,248,255}}, // 藍
  {{38,22,92}, {48,22,112}, {86,42,178}, {168,112,255},{206,178,255},{255,92,200}, {60,200,255}, {255,240,190}}  // 星空
};

// 龍頭（面向右 26x17，原尺寸細緻像素）
const char* const DRAGON_HEAD[17] = {
  "....hh....................",
  ".....hh...hh..............",
  "......hh.hh...............",
  "..hh...hhh................",
  "....hhhhh.................",
  "........hhyyyy............",
  ".........yLLLLyy......y...",
  "........yyyyrrrLy....yLy..",
  ".......yyyywwkryyyyyyyLLy.",
  "......yyyyyywwyyyyyyyyyyky",
  "......ooyyyyyyyyyyLLLLyyy.",
  ".....oooyyyyrrrrrrrrrrrr..",
  ".....oooyyrrrwrrrrwrr.....",
  "......ooyyrrrrrrrr........",
  ".......ooyywrrrwyy........",
  "........oobbbbbbbby.......",
  "...........bbbbb.........."
};

// 龍頭的厚度（sprite stacking）：側臉的每一格往左右兩邊疊 lo..hi 層，角分成左右兩支、臉頰寬、鼻子窄
void dragonHeadDepth(int row, int col, char ch, int &lo, int &hi) {
  lo = 0;
  if (ch == 'h') {                                            // 角：越往上越往外張
    static const uint8_t HORN_LO[6] = {7, 6, 5, 4, 3, 2};
    lo = hi = HORN_LO[min(row, 5)];
    return;
  }
  if (row <= 7 && col >= 20) { lo = 1; hi = 2; return; }      // 兩個鼻孔
  hi = (col < 8) ? 4 : (col < 15) ? 5 : (col < 18) ? 4 : (col < 23) ? 3 : 2;
  if (row <= 6)       hi = min(hi, 3);                        // 頭頂和下巴收圓
  else if (row == 7)  hi = min(hi, 4);
  else if (row >= 14) hi = min(hi, 3);
}
void spawnAngryMark(float x, float y);
inline float dgEase(float p) { p = constrain(p, 0.0f, 1.0f); return p * p * (3.0f - 2.0f * p); }
inline float dgMix(float a, float b, float p) { return a + (b - a) * p; }
static inline q16 dgEase(q16 p) { p = constrain(p, q16(0), q16(1)); return p * p * (3.0f - 2.0f * p); }
static inline q16 dgMix(q16 a, q16 b, q16 p) { return a + (b - a) * p; }

// ---- 神龍的特別動作 ----
// 頭當成一個會轉向的點：有方向、有速度，只能慢慢轉，身體沿著頭走過的路跟上。所以開始和結束都接得上，不會跳
#define DG_CURL 1      // 神龍的睡姿：0 = 微微彎著、1 = 盤成一圈
// 0 = 醒著、1 = 睡著，中間是越游越慢；休息也一樣
float nodT[7] = {}, restT[7] = {9, 14, 6, 19, 11, 23, 16}, restK[7] = {}, nodV[7] = {}, napK = 0.0f, lazyK = 0.0f, napD = 47.0f; bool napOut = false;      // napOut：神龍盤好了，接下來是游出來；napD：游出來時要往前多遠
 uint8_t nodOn = 0, restOn = 0;
enum DragonAct : uint8_t { DA_NONE, DA_LOOP, DA_COIL, DA_PEARL, DA_LEAP, DA_BREATH, DA_RIDE, DA_BLINK, DA_HOLE, DA_STARS, DA_SPLIT, DA_GALAXY, DA_GATE, DA_COUNT };   // 翻筋斗、盤成一圈、追龍珠、躍出水面、吐息、載螃蟹；穿裂縫、流星雨聚成黑洞、星座、分身、龍角充能只有星空龍會
const int DG_N = 72;
float    dgX[DG_N], dgY[DG_N];                            // 身體每一節的位置（0 = 脖子）
float    dgArcSide = 1.0f;
uint8_t  dgAct = DA_NONE, dgLastAct = DA_NONE;
float    gateWait = 900.0f;                               // 龍門至少隔 45～75 分鐘才會再出現
float    dgActT = 0.0f, dgActWait = 14.0f, dgHead = 0.0f, dgSpeed = 0.0f, dgHX = 0.0f, dgHY = 0.0f;
float    dgTurned = 0.0f, dgSide = 1.0f, dgPhi = 0.0f, dgRad = 0.0f, dgBreath = 0.0f;
float    dgPearlX = 0.0f, dgPearlY = 0.0f, dgPearlB = 0.0f, dgMouthX = 0.0f, dgMouthY = 0.0f, dgFaceA = 0.0f;
float    dgWayX[5], dgWayY[5];
uint8_t  dgWay = 0;
float    dgOrbit = 0.0f;                                  // 龍珠繞到哪個角度
uint8_t  dgCatch = 0;                                     // 追龍珠：0 = 追、1 = 龍珠停下來等、2 = 龍用嘴接住了
float    dgCatchT = 0.0f;
Rift     dgRift[2];                                       // 0 = 進去的裂縫（告別也用這個）、1 = 出來的裂縫
float    dgIn = 0.0f, dgOut = DG_N;                       // 前面幾節已經進了裂縫、從第幾節開始還沒出來
uint8_t  dgStarStage = 0;                                 // 告別演到哪：0 = 還沒、1 = 游到定位、2 = 揮爪、3 = 游進去
float    dgStarSide = 1.0f, dgStarWait = 0.0f, dgStarY = 0.0f;
// 跟著龍鑽進裂縫的魚，最多兩條，一左一右；gagN = 現在在處理第幾條
struct GagState { int i = -1; uint8_t p = 0; float t = 0.0f, e = 1.0f, a = 0.0f, y = 0.0f, all = 0.0f; };
GagState gagS[2];
uint8_t  gagN = 0;
#define dgGag    gagS[gagN].i
#define dgGagP   gagS[gagN].p
#define dgGagT   gagS[gagN].t
#define dgGagE   gagS[gagN].e
#define dgGagA   gagS[gagN].a
#define dgGagY   gagS[gagN].y
#define dgGagAll gagS[gagN].all
//                                                        // 1 = 湊過去看、2 = 鑽進去、3 = 在裡面、4 = 被踢出來、5 = 頭暈
float    dgAfter = 0.0f;                                  // 裂縫合起來之後過了幾秒（衝擊波和星座）
float    dgCut = 9.0f;                                    // 裂縫由上往下裂到哪裡（-1 = 最上面、1 = 最下面、9 = 不是用爪子劃的）
const float DG_PAST = 30.0f;                              // 過了裂縫中線多遠才把那一節收起來（中線後面都不畫）
int      dgSeamK = -1;                                    // 正在穿哪一個裂縫（-1 = 沒有）
float    dgSeamS = 1.0f;                                  // 中線的哪一邊看不到：1 = 右邊、-1 = 左邊
void dgSeamFind(const Fish &f) {
  dgSeamK = -1;
  if (f.dying) { if (dgStarStage == 3 && dgVar(f.variant) == 4) { dgSeamK = 0; dgSeamS = dgStarSide; } }
  else if (dgAct == DA_BLINK && dgWay != 1) { dgSeamK = dgWay ? 1 : 0; dgSeamS = dgWay ? (dgRift[1].x < VIEW_X0 + VIEW_W * 0.5f ? -1.0f : 1.0f) : dgStarSide; }
}
bool dgPast(float x, float y) { if (dgSeamK < 0) return false; const Rift &r = dgRift[dgSeamK]; return (x - (r.x - (y - r.y) * 0.26f)) * dgSeamS > 0.0f; }
// 畫龍之前先記住中線後面的畫面，畫完放回去：龍就像從裂縫正中間穿進去
struct DgSeam {
  uint16_t *keep = nullptr; int x0 = 0, y0 = 0, w = 0, h = 0;
  DgSeam(const Fish &f) {
    dgSeamFind(f); if (dgSeamK < 0) return;
    const Rift &r = dgRift[dgSeamK]; const int xa = (int)r.x + (dgSeamS > 0 ? -12 : -62), xb = (int)r.x + (dgSeamS > 0 ? 62 : 12);
    x0 = max(0, xa); w = min(SCREEN_W, xb) - x0; y0 = max(0, (int)r.y - 42); h = min(SCREEN_H, (int)r.y + 43) - y0; if (w <= 0 || h <= 0) return;
    keep = (uint16_t *)malloc(w * h * 2); if (keep) for (int i = 0; i < h; i++) memcpy(keep + i * w, canvasBuf + (y0 + i) * SCREEN_W + x0, w * 2);
  }
  ~DgSeam() {
    if (!keep) return;
    const Rift &r = dgRift[dgSeamK];
    for (int i = 0; i < h; i++) { const int m = constrain((int)(r.x - (y0 + i - r.y) * 0.26f) - x0, 0, w); if (dgSeamS > 0) memcpy(canvasBuf + (y0 + i) * SCREEN_W + x0 + m, keep + i * w + m, (w - m) * 2); else memcpy(canvasBuf + (y0 + i) * SCREEN_W + x0, keep + i * w, m * 2); }
    free(keep);
  }
};
// 分身：先把龍單獨畫好，再把本尊和左右相反的分身半透明地疊回畫面
static const RGB STAR_SPLIT[2] = {{120, 240, 255}, {255, 130, 230}};
static inline uint16_t mixCol(uint16_t a, uint16_t b, int k);
float dgSplitB = 0.0f, dgCalm = 0.0f; bool dgTwin = false;      // 分身有多明顯；身體擺動收起來多少（重合時兩條才會剛好疊住）；現在要不要有分身
float dgSplitA() { return dgEase(dgSplitB); }
void splitUpdate(float t) {
  static float last = 0.0f; const float dt = constrain(t - last, 0.0f, 0.1f); last = t; const bool on = dgAct == DA_SPLIT; if (!on) dgTwin = false;
  dgSplitB = dgTwin ? min(1.0f, dgSplitB + dt * 2.0f) : max(0.0f, dgSplitB - dt * 1.7f);
  const float to = on && dgWay != 3 ? 1.0f : 0.0f; dgCalm += (to - dgCalm) * min(1.0f, dt * 5.0f);
}
struct DgSplit {
  RowKeep keep; int x0 = 0, y0 = 0, w = 0, h = 0; float A = 0.0f;
  DgSplit(const Fish &f) {
    A = f.dying ? 0.0f : dgSplitA(); if (A < 0.02f) return;
    float xa = 999, xb = -999, ya = 999, yb = -999; for (int i = 0; i < DG_N; i += 3) { xa = min(xa, dgX[i]); xb = max(xb, dgX[i]); ya = min(ya, dgY[i]); yb = max(yb, dgY[i]); }
    x0 = max(0, (int)xa - 30); w = min(SCREEN_W, (int)xb + 31) - x0; y0 = max(0, (int)ya - 30); h = min(SCREEN_H, (int)yb + 31) - y0; if (w <= 0 || h <= 0) return;
    if (keep.make(w, h)) for (int i = 0; i < h; i++) { uint16_t *p = canvasBuf + (y0 + i) * SCREEN_W + x0; memcpy(keep(i), p, w * 2); memset(p, 0, w * 2); }
  }
  ~DgSplit() {
    if (!keep) return;
    static uint16_t line[SCREEN_W]; const int cx = (int)(VIEW_X0 + VIEW_W * 0.5f), k = -256, solid = 16 - (int)(A * 3), ghost = (int)(A * 12.5f), tint = (int)(A * 5); const uint16_t pink = canvas.color565(255, 90, 220), cyan = canvas.color565(40, 240, 255);
    struct Ink { uint16_t v, g, p, g0, p0; }; static Ink tab[64]; memset(tab, 0, sizeof(tab));      // 龍身上的顏色不多，每種顏色只混一次；g = 分身、p = 本尊，g0、p0 = 疊在黑色上的結果
    auto ink = [&](uint16_t v) -> const Ink & { Ink &q = tab[(uint16_t)(v * 40503u) >> 10]; if (q.v != v) { const uint16_t c = swap565(v); q.v = v; q.g = mixCol(c, cyan, tint + 1); q.p = mixCol(c, pink, tint); q.g0 = swap565(mixCol(0, q.g, ghost)); q.p0 = swap565(mixCol(0, q.p, solid)); } return q; };
    for (int i = 0; i < h; i++) {
      uint16_t *row = canvasBuf + (y0 + i) * SCREEN_W; memcpy(line, row + x0, w * 2); memcpy(row + x0, keep(i), w * 2);
      int a = 0, b = w; while (a < b && !line[a]) a++; while (b > a && !line[b - 1]) b--;      // 只看這一行有龍的那一段
      for (int j = a; j < b; j++) { const uint16_t v = line[j]; if (!v) continue; const int x = cx + ((x0 + j - cx) * k >> 8); if (x < VIEW_X0 || x > VIEW_X1) continue; const Ink &q = ink(v); row[x] = row[x] ? swap565(mixCol(swap565(row[x]), q.g, ghost)) : q.g0; }
      for (int j = a; j < b; j++) { const uint16_t v = line[j]; if (!v) continue; const Ink &q = ink(v); uint16_t &d = row[x0 + j]; d = d ? swap565(mixCol(swap565(d), q.p, solid)) : q.p0; }
    }
  }
};
bool dgInRift() { return dgIn > 0.0f || dgOut < DG_N; }
// 龍的星座：前 8 顆是身體，8~13 是頭（角、眉、鼻、嘴角、下巴、喉嚨），再來是爪子和尾巴
static const int8_t DGC[19][2] = {{-76, 10}, {-58, -12}, {-36, -18}, {-16, -2}, {4, 16}, {26, 14}, {42, -4}, {58, -14}, {42, -38}, {68, -29}, {95, -23}, {75, -14}, {91, -5}, {64, -4}, {-46, 8}, {14, 38}, {-94, -4}, {-90, 27}, {-98, 12}};
void dgStarPt(int i, float side, float &x, float &y, float k = 1.0f) { x = VIEW_X0 + VIEW_W * 0.5f + DGC[i][0] * side * k; y = WATER_SURFACE_Y + 82.0f + DGC[i][1] * k; }
const float HOLO_EVERY = 8.0f;                            // 全息呼吸光隔幾秒一次
const float HOLO_W = 36.0f;                               // 呼吸光有多長（幾節龍身）
static inline uint16_t mixCol(uint16_t a, uint16_t b, int k) {      // k：0 = a、16 = b
  if (k <= 0) return a; if (k >= 16) return b;
  const int r = (a >> 11) * (16 - k) + (b >> 11) * k, g = ((a >> 5) & 63) * (16 - k) + ((b >> 5) & 63) * k, l = (a & 31) * (16 - k) + (b & 31) * k; return (uint16_t)((r >> 4) << 11 | (g >> 4) << 5 | (l >> 4));
}
float dgHoleX = 0.0f, dgHoleY = 0.0f, dgHoleR = 0.0f, dgEatT = 0.0f;      // 黑洞在哪、多大；抓到多久了
bool dgHolding() { return dgAct == DA_HOLE && dgWay == 2; }
// ---- 黑洞形態：吃下黑洞後，身體從頭到尾慢慢變成深黑的宇宙，邊緣一圈流動的光，時間到再從頭到尾慢慢變回來 ----
const float VOID_SEC = 3600.0f;                          // 維持一小時
int voidAt(int i) {                                       // 第 i 節變了多少：0 = 原樣、16 = 全變
  if (dgVoidT <= 0.0f) return 0;
  float k = constrain(((VOID_SEC - dgVoidT) * 34.0f - 10.0f - i) / 16.0f, 0.0f, 1.0f);
  if (dgVoidT < 4.0f) k = min(k, constrain(1.0f - ((4.0f - dgVoidT) * 27.0f - 12.0f - i) / 16.0f, 0.0f, 1.0f));
  return (int)(k * 16.0f + 0.5f);
}
uint16_t voidRim(int n) {                                 // 光環的顏色：白金 → 橘 → 洋紅 → 紫，一直循環
  static uint16_t lut[64]; static bool ready = false;
  if (!ready) { ready = true; static const RGB K[4] = {{255, 240, 180}, {255, 150, 30}, {255, 40, 140}, {150, 60, 255}};
    for (int i = 0; i < 64; i++) { const RGB &a = K[i >> 4], &b = K[((i >> 4) + 1) & 3]; const int q = i & 15; lut[i] = canvas.color565((a.r * (16 - q) + b.r * q) >> 4, (a.g * (16 - q) + b.g * q) >> 4, (a.b * (16 - q) + b.b * q) >> 4); } }
  return lut[n & 63];
}
float holeSize(float T);

const float HOLE_T0 = 4.2f, HOLE_END = 7.2f, EAT_T = 2.75f;                              // 流星幾秒聚成黑洞、龍幾秒去抓它、抓到後幾秒吃掉
bool dgHidden() { return dgIn > 20.0f || dgOut < 22.0f; }
void dgRiftReset() { dgIn = 0.0f; dgOut = DG_N; dgRift[0].open = dgRift[1].open = 0.0f; gagS[0].i = gagS[1].i = -1; gagN = 0; dgCut = 9.0f; }
float    dgDieDir = 1.0f, dgDieOff = 0.0f;                // 告別時往哪邊盤、從哪個角度開始盤
uint32_t dgFrameNo = 0, dgActFrame = 0;                                   // 最後一次由特別動作控制的是第幾張畫面

// 載螃蟹：0 = 沒事、1 = 停在原地，龍正要來接（還沒發現）、2 = 正被帶到背上、3 = 在背上、4 = 掉下來、5 = 驚魂未定
uint8_t crabRide = 0;
float   crabRideT = 0.0f, crabLift = 0.0f, crabFallV = 0.0f, crabFromX = 0.0f, crabDropX = 0.0f;
float   dgSeatX = 0.0f, dgSeatY = 0.0f, dgSeatA = 0.0f, dgLegT = 0.0f;
float   crabTilt = 0.0f;                                  // 螃蟹順著龍身歪多少（弧度，正 = 順時針）
const float DG_SKIM = VIEW_Y1 - 21.0f;                    // 接螃蟹時頭貼到多低
const int DG_SEAT = 17;                                   // 坐在第幾節

extern float crabSnowT;
bool canCrabRide() {
  return crab.active && !crab.dying && !corpseCrab.active && crabRide == 0 && crabSnowT <= 0.0f && (crab.mode == CRAB_WALK || crab.mode == CRAB_WAVE || crab.mode == CRAB_HIDE);
}
void dropCrab() {
  crabRide = 4; crabRideT = 0.0f; crabFallV = 0.0f;
  crab.vx = constrain((float)fastCos(dgHead) * 0.55f, -0.5f, 0.5f);
}
// 背上的位置（龍畫好之後才知道），所以在畫螃蟹之前算
void placeRidingCrab() {
  float lean = 0.0f;
  if (crabRide == 2 || crabRide == 3) {
    lean = dgSeatA;
    if (fabsf(lean) > 1.15f && fabsf(crabTilt) > 0.3f && lean * crabTilt < 0.0f) lean = -lean;       // 龍身接近垂直時留在原來那一側，不要左右跳
    lean = constrain(lean, -1.35f, 1.35f);
    if (crabRide == 2) lean *= dgEase(crabRideT / 0.55f);
  }
  crabTilt += (lean - crabTilt) * min(1.0f, 0.30f * gFrameScale);
  if (crabRide != 2 && crabRide != 3) return;
  float lift = max(0.0f, VIEW_Y1 - dgSeatY);
  if (crabRide == 3) {
    float k = min(1.0f, 0.55f * gFrameScale);
    crab.x += (dgSeatX - crab.x) * k; crabLift += (lift - crabLift) * k;
  } else {
    float e = dgEase(crabRideT / 0.55f);
    crab.x = dgMix(crabFromX, dgSeatX, e); crabLift = dgMix(0.0f, lift, e) + fastSin(e * 3.1415927f) * 13.0f;
  }
}
// 下一個要游去的地方：左右輪流，深度隨機
void pickRideWay() {
  bool right = dgHX < VIEW_X0 + VIEW_W * 0.5f;
  dgWayX[0] = right ? VIEW_X1 - 42.0f - random(0, 30) : VIEW_X0 + 42.0f + random(0, 30);
  dgWayY[0] = WATER_SURFACE_Y + 38.0f + random(0, 70);
  dgLegT = 0.0f;
}

static inline float dgWrap(float a) { while (a > 3.1415927f) a -= 6.2831853f; while (a < -3.1415927f) a += 6.2831853f; return a; }

// 動作結束或被打斷（看到飼料、睡著、跨年…）：把目前的方向換算成平常的轉身角度，接回一般游動
void releaseDragonAct(Fish &f) {
  if (dgAct == DA_NONE) return;
  dgLastAct = dgAct;
  dgAct = DA_NONE;
  dgBreath = 0.0f;
  if (dgInRift()) dgFresh = true;                         // 穿到一半被打斷：身體重新排好
  dgRiftReset();
  dgActWait = 20.0f + random(0, 26);
  float dir = (fastCos(dgHead) >= 0.0f) ? 1.0f : -1.0f;
  f.vx = dir * 0.7f;
  f.targetVx = dir * (0.62f + random(0, 6) * 0.09f);
  f.baseY = f.depthGoal = constrain(f.y, WATER_SURFACE_Y + 26.0f, (float)(VIEW_Y1 - 46));
}

// ---- 星空龍：龍繞圈轉出一個大銀河，外星人的飛碟從中間飛出來，和龍繞著銀河對打，輸了就舉白旗被吸回去 ----
static const char* const UFO_ART[12] = {
  ".........ccccccc.........",
  ".......ccWggggggcc.......",
  "......cWggggggggggc......",
  "......ccgkkgggkkgcc......",
  "......ccgkkgggkkgcc......",
  "......cccgggggggccc......",
  "...sssSSSSSSSSSSSSSsss...",
  ".ssSSSSSSSSSSSSSSSSSSSss.",
  "sSSSSSSSSSSSSSSSSSSSSSSSs",
  ".ddd1dddd2dddd3dddd4dddd.",
  "....ddddddddddddddddd....",
  ".........eeeeeee........."
};
static const char* const ALIEN_ART[14] = {
  ".g.....g.",
  "..g...g..",
  ".ggggggg.",
  "ggggggggg",
  "gkkkgkkkg",
  "gkkkgkkkg",
  "ggkgggkgg",
  ".ggggggg.",
  ".ggrrrgg.",
  "..ggggg..",
  ".ggggggg.",
  ".g.ggg.g.",
  "..ggggg..",
  "..gg.gg.."
};
struct GalShot { bool on; bool mine; bool big; float x, y, vx, vy, life; };
GalShot galShot[6];
float galA = 0.0f, ufoX = 0.0f, ufoY = 0.0f, ufoK = 0.0f, ufoHit = 0.0f, galHitX = 0.0f, galHitY = 0.0f, galHitT = 9.0f, galLoseT = -1.0f, galLoseX = 0.0f, galLoseY = 0.0f, galWaitU = 0.0f;
const float GAL_OPEN = 4.0f, GAL_FIGHT = 6.0f, GAL_STOP = 1.4f;       // 銀河轉好、開打、打架時吐息噴幾秒
uint8_t galMode = 0, galRound = 0;                        // 0 = 繞圈、1 = 轉頭瞄準、2 = 張嘴射擊、3 = 吐息；第幾回合（第 2 回合吐息、第 4 回合放大招）
float galModeT = 0.0f, galUA = 0.0f, galBreathT = -1.0f, galPush = 0.0f;
int8_t galSpot[MAX_FISH];                                 // 每條魚躲在哪個角落
float dgJaw = 0.0f;                                       // 嘴巴張多開
float breathClock() { return dgAct == DA_BREATH ? dgActT - 0.8f : dgAct == DA_GALAXY ? galBreathT : -1.0f; }
bool galScary() { return dgAct == DA_GALAXY && dgActT > GAL_OPEN && galLoseT < 2.0f; }
static float galCX() { return VIEW_X0 + VIEW_W * 0.5f; }
static float galCY() { return WATER_SURFACE_Y + 82.0f; }
void galStart() { for (auto &b : galShot) b.on = false; galA = ufoK = ufoHit = 0.0f; galHitT = 9.0f; galLoseT = -1.0f; ufoX = galCX(); ufoY = galCY(); galWaitU = 0.3f; galMode = galRound = 0; galModeT = galPush = 0.0f; galBreathT = -1.0f; galUA = 0.0f; for (auto &q : galSpot) q = -1; }
static void galFire(bool mine, bool big, float x, float y, float tx, float ty) {
  for (auto &b : galShot) if (!b.on) { const float dx = tx - x, dy = ty - y, l = sqrtf(dx * dx + dy * dy) + 0.01f, v = mine ? 150.0f : 125.0f; b = {true, mine, big, x, y, dx / l * v, dy / l * v, 1.6f}; return; }
}
void galFight(float dt, float s) {
  const float cx = galCX(), cy = galCY(), T = dgActT;
  galA = dgEase(T / GAL_OPEN); galHitT += dt; ufoHit = max(0.0f, ufoHit - dt);
  if (galLoseT < 0.0f && T > GAL_OPEN) {                    // 飛碟：從亮核裡飛出來，待在龍的對面；龍瞄準時它只慢慢飄
    const float opp = atan2f((dgHY - cy) * 1.7f, dgHX - cx) + 3.1415927f;
    if (ufoK <= 0.0f) galUA = opp; else if (galMode == 0) galUA = dgWrap(galUA + constrain(dgWrap(opp - galUA), -2.6f * dt, 2.6f * dt)); else galUA = dgWrap(galUA + dgSide * 0.22f * dt);
    const float out = dgEase((T - GAL_OPEN) / 1.6f); ufoK = max(0.01f, out);
    const float ax = ufoX - dgMouthX, ay = ufoY - dgMouthY, al = sqrtf(ax * ax + ay * ay) + 0.01f; const bool blown = galMode == 3 && galBreathT > 0.25f && galBreathT < GAL_STOP + 0.3f && al < 110.0f;
    galPush += ((blown ? 15.0f : 0.0f) - galPush) * min(1.0f, dt * 4.0f); if (blown) ufoHit = 0.12f;
    const float tx = constrain(cx + fastCos(galUA) * 70.0f * out + ax / al * galPush, VIEW_X0 + 22.0f, VIEW_X1 - 22.0f), ty = constrain(cy + fastSin(galUA) * 40.0f * out + fastSin(T * 4.2f) * 4.0f + ay / al * galPush, WATER_SURFACE_Y + 14.0f, VIEW_Y1 - 26.0f), k = min(1.0f, dt * 5.0f); ufoX += (tx - ufoX) * k; ufoY += (ty - ufoY) * k;
    if (T > GAL_FIGHT && galMode != 3) { galWaitU -= dt; if (galWaitU <= 0.0f && galRound < 4) { galWaitU = 1.1f; const int n = random(0, 34); galFire(false, false, ufoX, ufoY + 6.0f, dgX[n], dgY[n]); } }
  }
  for (auto &b : galShot) if (b.on) {
    if (b.mine && galLoseT < 0.0f) { const float dx = ufoX - b.x, dy = ufoY - b.y, l = sqrtf(dx * dx + dy * dy) + 0.01f, k = min(1.0f, dt * 7.0f); b.vx += (dx / l * 150.0f - b.vx) * k; b.vy += (dy / l * 150.0f - b.vy) * k; }
    b.x += b.vx * dt; b.y += b.vy * dt; b.life -= dt;
    if (b.life <= 0.0f || b.x < VIEW_X0 - 6 || b.x > VIEW_X1 + 6 || b.y < WATER_SURFACE_Y || b.y > VIEW_Y1) { b.on = false; continue; }
    bool hit = false;
    if (b.mine) { const float dx = ufoX - b.x, dy = ufoY - b.y; hit = galLoseT < 0.0f && dx * dx + dy * dy < 130.0f; if (hit) { ufoHit = 0.45f; if (b.big) { galLoseT = 0.0f; galLoseX = ufoX; galLoseY = ufoY; } } }
    else for (int n = 0; n < 60 && !hit; n += 5) { const float dx = dgX[n] - b.x, dy = dgY[n] - b.y; hit = dx * dx + dy * dy < 80.0f; }
    if (hit) { b.on = false; if (!b.mine) { galHitX = b.x; galHitY = b.y; galHitT = 0.0f; } const int m = b.big ? 14 : 7; for (int k = 0; k < m; k++) { const float a = k * 6.2832f / m, v = b.big ? 1.9f : 1.2f; spawnSparkleVel(b.x, b.y, fastCos(a) * v, fastSin(a) * v, b.mine ? (k & 1 ? RGB{255, 210, 120} : RGB{255, 120, 220}) : RGB{120, 255, 150}, b.big ? 3 : 2, 20.0f, false); } }
  }
  if (galLoseT >= 0.0f) {                                   // 打輸了：飛碟冒煙打轉，被銀河吸回去
    galLoseT += dt; const float q = dgEase(galLoseT / 2.4f), a = galLoseT * 4.0f; ufoK = 1.0f - 0.9f * q;
    ufoX = dgMix(galLoseX, cx, q) + fastSin(a) * 12.0f * (1.0f - q); ufoY = dgMix(galLoseY, cy, q) + fastCos(a) * 7.0f * (1.0f - q);
    if (galLoseT < 2.2f && chance(3)) spawnSparkleVel(ufoX, ufoY - 4, random(-4, 5) * 0.06f, -0.6f, {150, 150, 165}, 3, 26.0f, false);
    galA = min(galA, 1.0f - dgEase((galLoseT - 3.1f) / 1.3f));
  }
}
// 打架時龍往哪裡游：繞圈 → 轉頭對準飛碟 → 對準了才張嘴攻擊
void galSteer(float dt, float &gx, float &gy, float &want, float &rate) {
  const float cx = galCX(), cy = galCY(), open = dgEase((dgActT - 1.2f) / (GAL_OPEN - 1.2f)), a = atan2f((dgHY - cy) * 1.55f, dgHX - cx) + dgSide * 0.62f, was = galModeT;
  gx = cx + fastCos(a) * dgMix(40.0f, 74.0f, open); gy = cy + fastSin(a) * dgMix(28.0f, 47.0f, open); want = dgActT < GAL_FIGHT ? 84.0f : galLoseT < 0.0f ? 88.0f : 50.0f; rate = 4.4f; galModeT += dt;
  if (galLoseT >= 0.0f || dgActT < GAL_FIGHT) { galMode = 0; galModeT = min(galModeT, 0.6f); galBreathT = -1.0f; return; }
  const float dx = ufoX - dgMouthX, dy = ufoY - dgMouthY, dist = sqrtf(dx * dx + dy * dy), off = fabsf(dgWrap(atan2f(dy, dx) - dgFaceA)); const bool breath = galRound == 1, big = galRound >= 3;
  if (galMode == 0) { if (galModeT > 1.0f) { galMode = 1; galModeT = 0.0f; } return; }
  gx = ufoX; gy = ufoY; rate = 5.5f;
  if (galMode == 1) {
    want = breath && dist > 74.0f ? 84.0f : dist < 46.0f ? 16.0f : 40.0f;
    if (off < 0.20f && galModeT > 0.25f && (!breath || dist < 84.0f)) { galMode = breath ? 3 : 2; galModeT = 0.0f; }
    else if (galModeT > 2.6f) { galMode = galModeT = 0.0f; }                                      // 一直對不準就再繞一圈
  } else if (galMode == 2) {                                // 張嘴，連射兩發；最後一回合先聚氣，再射一顆大的
    want = 12.0f; const float t0 = big ? 0.60f : 0.18f;
    if (big && galModeT < t0 && chance(2)) { const float b = random(0, 628) * 0.01f; spawnSparkleVel(dgMouthX + fastCos(b) * 18, dgMouthY + fastSin(b) * 18, -fastCos(b) * 1.1f, -fastSin(b) * 1.1f, {255, 150, 240}, 2, 16.0f, false); }
    if (was < t0 && galModeT >= t0) galFire(true, big, dgMouthX, dgMouthY, ufoX, ufoY);
    if (!big && was < 0.50f && galModeT >= 0.50f) galFire(true, false, dgMouthX, dgMouthY, ufoX, ufoY);
    if (galModeT > (big ? 1.1f : 0.80f)) { galMode = 0; galModeT = big ? 0.4f : 0.0f; if (!big) galRound++; }
  } else {                                                  // 吐息：一直對著飛碟，噴完等星星散掉才轉頭
    want = 10.0f; galBreathT = galModeT; if (galModeT > GAL_STOP + 0.75f) { galMode = 0; galModeT = 0.0f; galBreathT = -1.0f; galRound++; }
  }
}
// ---- 魚躍龍門：缸底升起龍門和瀑布，龍繞著門飛；一條魚第一次被沖回來，第二次躍過門頂，變成金色、長出小龍角 ----
extern int limLeave; extern bool sharkOn; extern float hitA[]; extern uint8_t hitK[]; bool fishInFront(int i); LimFx *limOf(int i);
// 離其他魚最遠的空位（都在看得到的範圍裡）；被擋住的魚游去那裡，換到前面再表演
void openSpot(int me, float &bx, float &by) {
  float best = -1e9f; bx = fishes[me].x; by = fishes[me].y;
  for (int r = 0; r < 4; r++) for (int c = 0; c < 5; c++) {
    const float x = VIEW_X0 + 42.0f + (VIEW_W - 84.0f) * c / 4.0f, y = WATER_SURFACE_Y + 34.0f + (VIEW_Y1 - 52.0f - WATER_SURFACE_Y - 34.0f) * r / 3.0f; float d = 1e9f;
    for (int i = 0; i < MAX_FISH; i++) { const Fish &f = fishes[i]; if (i == me || !f.active) continue; if (f.species == SP_DRAGON) { for (int n = 0; n < DG_N; n += 6) { const float u = (dgX[n] - x) * 0.7f, v = dgY[n] - y; d = min(d, u * u + v * v); } } else { const float u = (f.x - x) * 0.7f, v = f.y - y; d = min(d, u * u + v * v); } }
    const float u = fishes[me].x - x, v = fishes[me].y - y; d = min(d, 3600.0f) - (u * u + v * v) * 0.02f;      // 夠空就挑近一點的
    if (d > best) { best = d; bx = x; by = y; }
  }
}
// 想表演但還沒排到最前面：等一下，還是被擋住就游去空位
bool waitFront(Fish &f, float dt) {
  static float held[MAX_FISH]; const int i = &f - fishes; if (fishInFront(i)) { held[i] = 0.0f; return false; }
  held[i] += dt; if (held[i] > 1.2f) { held[i] = 0.0f; float x, y; openSpot(i, x, y); f.depthGoal = y; f.roamTimer = 2.0f; if (fabsf(x - f.x) > 14.0f) f.targetVx = x > f.x ? 0.95f : -0.95f; }
  return true;
}
int   gateFish = -1;                                      // 要跳的那條魚
uint8_t gatePh = 0;                                       // 0 游到門前、1 第一次跳、2 聚氣、3 第二次跳、4 慶祝、5 收門
float gatePT = 0.0f, gateK = 0.0f, gateX0 = 0.0f, gateY0 = 0.0f, gateD = 1.0f, gateFlash = 9.0f, gateHorn[MAX_FISH]; int drawIdx = -1; uint8_t gateOrb = 0; float gateOrbT = 0.0f, gateOX = 0.0f, gateOY = 0.0f, gateLand = 9.0f, gateHelp = 0.0f;      // 門升起多少、起跳點、往哪邊跳、金光、小龍角還戴幾秒
const float GATE_H = 98.0f, GATE_HORN_SEC = 20.0f;
static float gateCX() { return VIEW_X0 + VIEW_W * 0.5f; }
static float gateBase() { return VIEW_Y1 - 13.0f; }
bool gateCan(int i) {
  const Fish &f = fishes[i]; const LimFx *L = limOf(i);
  return f.active && !f.dying && !f.corpse && !f.sleeping && f.species != SP_DRAGON && f.angryTimer <= 0.0f && f.age < f.maxAge && getLifeStage(f) >= 2 && i != limLeave && iceHold[i] <= 0.0f && hitT[i] <= 0.0f && !(L && L->a > 0.0f) && !(mating.active && (i == mating.maleIdx || i == mating.femaleIdx));
}
bool gateStart() {
  if (sharkOn || mating.active || gateK > 0.0f) return false;
  for (int i = 0; i < MAX_FISH; i++) { const LimFx *L = limOf(i); if (L && L->a > 0.0f) return false; }      // 有魚正在表演，等牠演完
  int n = 0, pick = -1; for (int i = 0; i < MAX_FISH; i++) if (gateCan(i) && random(0, ++n) == 0) pick = i;
  if (pick < 0) return false;
  gateFish = pick; gateOrb = 0; gateOrbT = 0.0f; gateHelp = 0.0f; gateLand = 9.0f; gatePh = 0; gatePT = 0.0f; gateFlash = 9.0f; gateD = fishes[pick].x < gateCX() ? 1.0f : -1.0f; return true;
}
// 龍珠：0 在龍身邊、1 丟下去、2 嵌在門頂。這時候龍珠不跟著龍，位置由這裡決定
bool gatePearl(float &x, float &y) {
  if (dgAct != DA_GATE || !gateOrb || gateOrb > 2) return false;
  const float cx = gateCX(), base = gateBase();
  if (gateOrb == 1) { const float q = min(1.0f, gateOrbT / 0.85f); x = dgMix(gateOX, cx, q); y = dgMix(gateOY, base - 3.0f, q * q) - 16.0f * fastSin(q * 3.1416f); return true; }
  x = cx; y = base - GATE_H * dgEase(gateK) - 5.0f; return true;
}
bool gateOver();                                          // 要跳的魚排到龍前面了嗎（門畫在龍後面，所以也在門前面）
static void gateNext(uint8_t p) { gatePh = p; gatePT = 0.0f; }
// 每一幀走一點：門升起、落下，金光淡掉，小龍角慢慢縮回去
void gateTick(float dt) {
  for (int i = 0; i < MAX_FISH; i++) gateHorn[i] = fishes[i].active && !fishes[i].corpse ? max(0.0f, min(gateHorn[i] - dt, hitK[i] == 0 && hitT[i] > 0.0f ? hitT[i] : 1.4f)) : 0.0f;      // 角跟著金色一起消失
       // 魚離開了就清掉，不會留給下一條
  gateFlash = min(9.0f, gateFlash + dt); const bool on = dgAct == DA_GATE; gateLand = min(9.0f, gateLand + dt); if (!on) { gateFish = -1; gateOrb = 0; gateHelp = 0.0f; }
  gateK = constrain(gateK + (on && gatePh < 5 ? (gateOrb == 2 ? dt / 2.2f : 0.0f) : on && gatePT < 0.7f ? 0.0f : -dt / 1.8f), 0.0f, 1.0f); if (!on) return;
  gatePT += dt; gateOrbT += dt;
  if (gateOrb == 0 && gatePh < 5) {                       // 對著缸底把龍珠丟下去
    const float dx = gateCX() - dgMouthX, dy = gateBase() - dgMouthY; if (!gateOver()) gateOrbT = 0.0f;
    else if (dy > 55.0f && (fabsf(dgWrap(atan2f(dy, dx) - dgFaceA)) < 0.65f || gateOrbT > 4.0f)) { gateOrb = 1; gateOrbT = 0.0f; gateOX = dgMouthX; gateOY = dgMouthY; }
  } else if (gateOrb == 1) {
    float x, y; gatePearl(x, y); if (chance(1)) spawnSparkleVel(x + random(-3, 4), y + random(-3, 4), 0.0f, -0.2f, {255, 222, 110}, 2, 24.0f, false);
    if (gateOrbT >= 0.85f) { gateOrb = 2; gateLand = 0.0f; for (int k = 0; k < 14; k++) { const float a = 3.1416f + k * 0.2417f; spawnSparkleVel(gateCX(), gateBase(), fastCos(a) * 2.0f, fastSin(a) * 1.5f, k & 1 ? RGB{255, 216, 90} : RGB{255, 250, 215}, 3, 28.0f, false); } }
  } else if (gatePh == 5) { gateOrb = gateOrb == 2 ? 3 : gateOrb; }      // 龍珠先飛回龍身邊，門才沉下去
  if (gateFish >= 0 && gatePh < 4) { const Fish &f = fishes[gateFish]; if (!f.active || f.dying || f.corpse || iceHold[gateFish] > 0.0f || gateFish == limLeave) { gateFish = -1; gateNext(5); } }
  if (gatePh == 4 && gatePT > 3.2f) { gateFish = -1; gateNext(5); }
  if (gateK > 0.0f && gateK < 1.0f && chance(3)) spawnSparkleVel(gateCX() + random(-44, 45), gateBase() - 1, random(-4, 5) * 0.08f, -0.35f, {196, 168, 116}, 2, 20.0f, false);      // 沙塵
}
// 正在跳的那條魚往哪裡游。回傳 true = 位置由這裡決定
bool gateSteer(Fish &f, int i, float dt, float step) {
  if (i != gateFish || dgAct != DA_GATE || gatePh > 3) return false;
  const float cx = gateCX(), top = gateBase() - GATE_H, d = gateD, wasX = f.x, wasY = f.y; float pitch = 0.0f, eff = 0.6f, face = d;
  f.sleeping = false; f.noSleep = max(f.noSleep, 6.0f);
  if (gatePh == 0) {                                      // 游到門前，看著門
    float tx = max(cx - 80.0f, VIEW_X0 + 40.0f), ty = VIEW_Y1 - 50.0f; if (d < 0.0f) tx = 2.0f * cx - tx; if (gateK <= 0.0f && gatePT > 1.0f) openSpot(i, tx, ty); const float dx = tx - f.x, dy = ty - f.y, v = 1.5f * step; f.x += constrain(dx * 0.08f * step, -v, v); f.y += constrain(dy * 0.06f * step, -v, v);
    if (fabsf(dx) > 8.0f) face = dx > 0.0f ? 1.0f : -1.0f; else eff = 0.35f;
    if (fabsf(dx) > 3.0f || fabsf(dy) > 4.0f || f.turnScale * d < 0.98f || gateK < 1.0f || !gateOver()) {} else { gateX0 = f.x; gateY0 = f.y; gateNext(1); }
    if (gatePh == 0 && gatePT > (gateK > 0.0f ? 22.0f : 10.0f)) { gateFish = -1; gateNext(5); return false; }      // 一直等不到，就算了
  } else if (gatePh == 1) {                               // 第一次：不夠高，撞到瀑布被沖下來
    const float q = min(1.0f, gatePT / 2.0f), hx = cx - d * 24.0f, hy = top + 34.0f; eff = 1.0f;
    if (q < 0.42f) { const float u = q / 0.42f; f.x = dgMix(gateX0, hx, u); f.y = dgMix(gateY0, hy, fastSin(u * 1.5708f)); pitch = -0.6f * (1.0f - u * 0.6f); }
    else { const float u = (q - 0.42f) / 0.58f; f.x = dgMix(hx, gateX0, dgEase(u)); f.y = dgMix(hy, gateY0, u * u * (2.0f - u)); pitch = 0.45f * fastSin(u * 12.0f) * (1.0f - u); if (gatePT - dt <= 0.84f) for (int k = 0; k < 14; k++) spawnSparkleVel(hx + d * 8, hy, -d * (0.3f + (k % 5) * 0.3f), (k % 7 - 4) * 0.3f, k & 1 ? RGB{225, 246, 255} : RGB{120, 204, 255}, 3, 24.0f, false); }
    if (q >= 1.0f) gateNext(2);
  } else if (gatePh == 2) {                               // 累了停在門前，等龍游過來對牠吐金光
    const float ex = f.x - dgMouthX, ey = f.y - dgMouthY, dist = sqrtf(ex * ex + ey * ey);
    if (gateHelp <= 0.0f) { if ((dist < 104.0f && dist > 56.0f && fabsf(dgWrap(atan2f(ey, ex) - dgFaceA)) < 0.45f) || gatePT > 7.0f) gateHelp = 0.001f; } else gateHelp += dt;
    const float q = constrain((gateHelp - 0.35f) / 1.35f, 0.0f, 1.0f); f.x = gateX0 - d * 7.0f * dgEase(q) + fastSin(gatePT * 46.0f) * 0.9f * q; f.y = gateY0 + (1.0f - q) * 1.6f * fastSin(gatePT * 2.4f); pitch = 0.14f - 0.40f * q; eff = 0.3f + 0.7f * q;
    if (q > 0.0f && chance(2)) { const float a = random(0, 628) * 0.01f; spawnSparkleVel(f.x + fastCos(a) * 27, f.y + fastSin(a) * 21, -fastCos(a) * 1.3f, -fastSin(a) * 1.0f, {255, 220, 100}, 2, 19.0f, false); }
    if (gateHelp >= 1.9f) { gateHelp = 0.0f; gateX0 = f.x; gateY0 = f.y; gateNext(3); }
  } else {                                                // 第二次：高高躍過門頂
    const float q = min(1.0f, gatePT / 1.75f), x1 = cx + d * 72.0f, y1 = gateBase() - 58.0f, apex = max(WATER_SURFACE_Y + 24.0f, top - 24.0f), up = dgMix(gateY0, y1, 0.5f) - apex;
    f.x = dgMix(gateX0, x1, q); f.y = dgMix(gateY0, y1, q) - up * 4.0f * q * (1.0f - q); pitch = -0.6f * (1.0f - 2.0f * q); eff = 1.0f;
    if (chance(1)) spawnSparkleVel(f.x - d * 12, f.y + random(-5, 6), -d * 0.25f, 0.15f, random(0, 2) ? RGB{255, 226, 110} : RGB{255, 250, 210}, 2, 26.0f, false);
    if (q >= 0.5f && gatePT - dt < 0.875f) {              // 躍過去的那一刻
      gateFlash = 0.0f; hitK[i] = 0; hitT[i] = GATE_HORN_SEC; hitA[i] = 0.0f; gateHorn[i] = GATE_HORN_SEC;
      for (int k = 0; k < 16; k++) { const float a = k * 0.3927f; spawnSparkleVel(f.x, f.y, fastCos(a) * 1.7f, fastSin(a) * 1.7f, k & 1 ? RGB{255, 214, 80} : RGB{255, 255, 220}, 3, 26.0f, false); }
    }
    if (q >= 1.0f) { for (int k = 0; k < MAX_FISH; k++) if (fishes[k].active && !fishes[k].dying && !fishes[k].corpse && !fishes[k].sleeping) spawnHeart(fishes[k].x, fishes[k].y - 16); f.roamTimer = 3.0f; f.climb = 0.3f; f.targetVx = d * 0.8f; gateNext(4); }
  }
  f.vx = constrain((f.x - wasX) / max(step, 0.05f), -1.2f, 1.2f); f.vy = constrain((f.y - wasY) / max(step, 0.05f), -0.6f, 0.6f);
  f.pitch += (pitch - f.pitch) * min(1.0f, 0.25f * step); f.turnScale += constrain(face - f.turnScale, -3.6f * dt, 3.6f * dt); if (gatePh < 4) f.targetVx = face * 0.6f;
  f.effort += (eff - f.effort) * min(1.0f, 0.12f * step); f.tailPhase += (0.10f + 0.34f * f.effort) * step; f.baseY = f.depthGoal = constrain(f.y, WATER_SURFACE_Y + 24.0f, (float)(VIEW_Y1 - 48));
  return true;
}
// 畫在最前面的：龍珠落地的光圈、龍吐到魚身上的金光
void drawGateFront(float t) {
  if (gateLand < 0.8f) { const float q = gateLand / 0.8f; glowDisc((int)gateCX(), (int)gateBase(), (int)(14 + 40 * q), {255, 210, 90}, 1.0f - q); for (int k = 0; k < 22; k++) { const float a = 3.1416f * k / 21.0f, r = 10 + 62 * q; cvFillRect((int)(gateCX() + fastCos(a) * r), (int)(gateBase() - fastSin(a) * r * 0.42f), 2, 2, canvas.color565((uint8_t)(255 * (1 - q)), (uint8_t)(222 * (1 - q)), (uint8_t)(120 * (1 - q)))); } }
  if (gateHelp <= 0.0f || gateFish < 0 || dgAct != DA_GATE) return;
  const Fish &f = fishes[gateFish]; const float dx = f.x - dgMouthX, dy = f.y - dgMouthY, len = max(1.0f, sqrtf(dx * dx + dy * dy)), nx = -dy / len, ny = dx / len;
  glowDisc((int)f.x, (int)f.y, (int)(34 * min(1.0f, gateHelp)), {255, 205, 80}, 0.8f * min(1.0f, gateHelp));
  for (int k = 0; k < 100; k++) {                          // 一顆一顆從嘴裡吐出來，兩股繞著飛到魚身上
    const float u = (gateHelp - k * 0.0135f) / 0.5f; if (u <= 0.0f || u >= 1.0f) continue;
    const float a = (k & 1) * 3.1416f + u * 9.0f - k * 0.1f, w = fastSin(a) * (3.0f + 9.0f * fastSin(u * 3.1416f)), m = min(1.0f, (1.0f - u) * 8.0f) * (fastCos(a) > 0.0f ? 1.0f : 0.80f); const int x = (int)(dgMouthX + dx * u + nx * w), y = (int)(dgMouthY + dy * u + ny * w), z = k % 3 == 0 ? 3 : 2;
    const uint16_t c = k % 3 ? canvas.color565((uint8_t)(255 * m), (uint8_t)(204 * m), (uint8_t)(66 * m)) : canvas.color565((uint8_t)(255 * m), (uint8_t)(248 * m), (uint8_t)(196 * m)); cvFillRect(x - 1, y - 1, z, z, c); if (k % 7 == 0) { cvFillRect(x - 3, y, 7, 1, c); cvFillRect(x, y - 3, 1, 7, c); }
  }
}
void drawGate(float t) {
  if (gateK <= 0.0f) return;
  const int cx = (int)gateCX(), base = (int)gateBase(), top = base - (int)(GATE_H * dgEase(gateK));      // 從沙裡慢慢升上來
  auto R = [&](int x, int y, int w, int h, uint16_t c) { y += top; h = min(h, base - y); if (h > 0) cvFillRect(cx + x, y, w, h, c); };
  const uint16_t ink = canvas.color565(58, 14, 20), red = canvas.color565(206, 44, 38), lit = canvas.color565(244, 100, 72), dk = canvas.color565(140, 24, 30), gold = canvas.color565(255, 204, 72), goldL = canvas.color565(255, 242, 170), goldD = canvas.color565(190, 122, 24), stone = canvas.color565(150, 156, 176), stoneD = canvas.color565(96, 100, 126);
  static uint16_t wat[6]; for (int k = 0; k < 6; k++) wat[k] = k < 2 ? canvas.color565(34, 104 + k * 22, 190 + k * 16) : k < 4 ? canvas.color565(70 + k * 16, 170 + k * 8, 244) : canvas.color565(214, 242, 255);
  // 瀑布：一條一條往下流，越下面水花越多
  for (int x = -28; x < 28; x += 2) {
    const int q = (x * 37 + 1999) % 23, len = 9 + (q & 3) * 4; const float off = fmodf(t * (58.0f + q * 1.6f) + q * 7, len * 8.0f);
    for (int k = -8; k < 12; k++) { int y0 = (int)(off + k * len), y1 = y0 + len; if (y1 <= 40 || y0 >= 98) continue; const int z = (((k + 8) & 7) * 5 + q * 3) % 11; y0 = max(y0, 40); R(x, y0, 2, min(y1, 98) - y0, wat[z == 0 ? 4 : z < 3 ? 3 : z < 6 ? 2 : z < 9 ? 1 : 0]); }
  }
  for (int k = 0; k < 9; k++) { const int w = 5 + (k * 5 + (int)(t * 9.0f)) % 5; R(-28 + k * 6, 98 - w, 7, w, k & 1 ? wat[4] : wat[3]); }
  for (int j = -1; j <= 1; j += 2) {                      // 兩根紅柱，金箍，石墩
    const int x = j * 32 - 4; R(x - 1, 26, 10, 72, ink); R(x, 26, 8, 72, red); R(x + 1, 26, 2, 72, lit); R(x + 6, 26, 2, 72, dk);
    for (int y = 44; y < 90; y += 20) { R(x - 1, y, 10, 3, gold); R(x - 1, y + 2, 10, 1, goldD); }
    R(x - 4, 88, 16, 10, stoneD); R(x - 3, 88, 14, 8, stone); R(x - 3, 88, 14, 2, canvas.color565(208, 214, 230));
  }
  R(-40, 34, 80, 7, ink); R(-39, 35, 78, 5, red); R(-39, 35, 78, 1, lit); for (int x = -36; x < 38; x += 8) R(x, 37, 3, 2, gold);
  // 屋頂：兩層金瓦，屋角往上翹
  for (int L = 0; L < 2; L++) { const int half = L ? 31 : 50, y0 = L ? 5 : 18, hh = L ? 8 : 10; for (int x = -half; x <= half; x++) { const int a = abs(x), e = max(0, a - half + 14), up = e * e / 22, in = max(0, a - half + 5) , h = hh - in; const bool rib = ((x + 60) % 5) == 0; if (h < 2) { R(x, y0 - up, 1, 3, gold); continue; } R(x, y0 - up - 1, 1, h + 2, ink); R(x, y0 - up, 1, h, rib ? goldD : gold); R(x, y0 - up, 1, 2, goldL); R(x, y0 - up + h - 2, 1, 2, goldD); } }
  R(-14, 0, 28, 5, ink); R(-13, 1, 26, 3, goldL); R(-5, -3, 11, 4, ink); R(-4, -2, 9, 2, gold);      // 屋脊，中間的座子放龍珠
  static const uint32_t SIGN[12] = {0x7DF0110,0x4513F7E,0x7DF0128,0x4511FFE,0x4511000,0x7DF1F7C,0x4010144,0x4011F7C,0x4010164,0x4011F5C,0x4012144,0x7013F62};               // 匾額：龍門
  R(-18, 27, 36, 18, ink); R(-17, 28, 34, 16, gold); R(-15, 30, 30, 13, canvas.color565(30, 34, 92)); for (int r = 0; r < 12; r++) for (int c = 0; c < 27; c++) if (SIGN[r] >> c & 1) R(c - 13, 30 + r, 1, 1, goldL);
  if (gateFlash < 0.9f) { const float q = gateFlash / 0.9f; const int fy = top - 22; glowDisc(cx, fy, (int)(22 + 50 * q), {255, 214, 90}, 0.95f * (1.0f - q)); for (int k = 0; k < 12; k++) { const float a = k * 0.5236f + 0.2f, r0 = 14 + 40 * q, r1 = r0 + 20 * (1 - q); cvLine(cx + (int)(fastCos(a) * r0), fy + (int)(fastSin(a) * r0), cx + (int)(fastCos(a) * r1), fy + (int)(fastSin(a) * r1), canvas.color565((uint8_t)(255 * (1 - q)), (uint8_t)(240 * (1 - q)), (uint8_t)(160 * (1 - q)))); } }
}

bool startDragonAct(Fish &f, uint8_t act) {
  float s = getFishScale(f);
  float a = atan2f(dgY[0] - dgY[4], dgX[0] - dgX[4]), dir = (fastCos(a) >= 0.0f) ? 1.0f : -1.0f;
  float x = dgX[0], y = dgY[0];
  const float L = VIEW_X0 + 22.0f, R = VIEW_X1 - 22.0f, T = WATER_SURFACE_Y + 14.0f, B = VIEW_Y1 - 26.0f;
  float room = (dir > 0.0f) ? R - x : x - L;
  if (fabsf(fastCos(a)) < 0.8f) return false;             // 正在掉頭，等一下再說
  dgSide = (y < (T + B) * 0.5f) ? 1.0f : -1.0f;           // 往空間大的那邊繞
  if (act == DA_LOOP || act == DA_COIL) {
    dgRad = (act == DA_LOOP ? 31.0f : 23.0f) * s;
    if (x - dgRad < L || x + dgRad > R || y + dgSide * dgRad * 2.0f < T || y + dgSide * dgRad * 2.0f > B) return false;
    dgSide *= dir;                                        // 換成「角度變大或變小」
  } else if (act == DA_LEAP) {
    if (room < 105.0f) return false;
    float w = min(1.25f, room / 120.0f) * dir;
    const float WX[5] = {26.0f, 52.0f, 72.0f, 94.0f, 116.0f};
    const float WY[5] = {min(B, y + 26.0f), WATER_SURFACE_Y + 24.0f, WATER_SURFACE_Y - 9.0f, WATER_SURFACE_Y + 26.0f, WATER_SURFACE_Y + 62.0f};
    for (int i = 0; i < 5; i++) { dgWayX[i] = x + WX[i] * w; dgWayY[i] = WY[i]; }
    dgWay = 0;
  } else if (act == DA_BREATH) {
    if (room < 84.0f) return false;
  } else if (act == DA_PEARL) {
    dgPhi = (dir > 0.0f) ? -1.2f : 1.2f + 3.1415927f;     // 從前方的位置開始追
    dgWay = (dir > 0.0f) ? 1 : 0;
  }
  if (act == DA_GATE) { if (!gateStart()) return false; gateWait = 2700.0f + random(0, 1800); dgSide = ((x - gateCX()) * fastSin(a) - (y - WATER_SURFACE_Y - 72.0f) * fastCos(a) >= 0.0f) ? 1.0f : -1.0f; }
  if (act == DA_GALAXY) { galStart(); dgSide = ((x - galCX()) * fastSin(a) - (y - galCY()) * fastCos(a) >= 0.0f) ? 1.0f : -1.0f; }
  if (act == DA_SPLIT) { dgWay = 0; dgPhi = dir; dgSide = x < VIEW_X0 + VIEW_W * 0.5f ? -1.0f : 1.0f; dgTwin = false; }
  if (act == DA_STARS) { dgWay = 0; dgStarSide = x < VIEW_X0 + VIEW_W * 0.5f ? 1.0f : -1.0f; }      // 從比較近的那一頭開始畫
  if (act == DA_HOLE) { dgWay = 0; dgEatT = 0.0f; dgHoleX = VIEW_X0 + VIEW_W * 0.5f; dgHoleY = WATER_SURFACE_Y + 86.0f; dgHoleR = 0.0f; }
  if (act == DA_HOLE) dgSide = ((x - (VIEW_X0 + VIEW_W * 0.5f)) * fastSin(a) - (y - WATER_SURFACE_Y - 88.0f) * fastCos(a) >= 0.0f) ? 1.0f : -1.0f;
  if (act == DA_BLINK) {
    if (room < 78.0f) return false;
    const float cx = VIEW_X0 + VIEW_W * 0.5f; dgRiftReset(); dgWay = 0; dgStarSide = dir;
    dgRift[0] = {x + dir * 58.0f, constrain(y, WATER_SURFACE_Y + 34.0f, VIEW_Y1 - 62.0f), 16.0f + 22.0f * s, 10.0f + 10.0f * s, 0.0f};
    dgRift[1] = {dgRift[0].x > cx ? VIEW_X0 + 34.0f + random(0, 16) : VIEW_X1 - 34.0f - random(0, 16), dgRift[0].y > (T + B) * 0.5f ? WATER_SURFACE_Y + 38.0f + random(0, 14) : VIEW_Y1 - 66.0f - random(0, 14), dgRift[0].h, dgRift[0].w, 0.0f};
  }
  if (act == DA_RIDE) {
    if (!canCrabRide()) return false;
    dgWay = 0;                                            // 0 = 去接、1 = 帶著游、2 = 去放下、3 = 游走
    dgRad = 7.0f + random(0, 40) * 0.1f;                  // 帶著游幾秒
    for (int k = 0; k < 8; k++) { crabDropX = VIEW_X0 + 28.0f + random(0, VIEW_W - 56); if (fabsf(crabDropX - crab.x) > 50.0f) break; }   // 放下的地方隨機，離上車的地方遠一點
  }
  dgAct = act; dgActT = 0.0f; dgTurned = 0.0f; dgBreath = 0.0f; dgCatch = 0; dgCatchT = 0.0f;
  dgHead = a; dgHX = x; dgHY = y;
  dgSpeed = 34.0f;
  return true;
}

// 回傳 true = 這張畫面由特別動作控制
// 星空龍穿過裂縫，從魚缸另一邊出來
bool dragonBlink(Fish &f, float dt, float step) {
  Rift &A = dgRift[0], &B = dgRift[1];
  const float s = getFishScale(f), spd = 66.0f * (0.4f + 0.6f * min(1.0f, s)), seg = 0.98f * s; float dir = fastCos(dgHead) >= 0.0f ? 1.0f : -1.0f;
  if (dgWay == 0) {
    A.open = dgEase(dgActT / 0.7f); dir = dgStarSide;
    const float gx = A.x + dir * DG_PAST - dgHX, gy = A.y - dgHY, d = sqrtf(gx * gx + gy * gy), m = (dgActT < 0.6f ? 16.0f : spd) * dt;
    if (d > m) { dgHX += gx / d * m; dgHY += gy / d * m; }
    else { dgHX += gx; dgHY += gy; dgIn += spd / seg * dt; }
    if (dgIn >= DG_N) { dgIn = DG_N; dgWay = 1; dgCatchT = 0.0f; }
  } else if (dgWay == 1) {
    dgCatchT += dt; A.open = 1.0f - dgEase(dgCatchT / 0.4f); B.open = dgEase((dgCatchT - 0.25f) / 0.6f);
    if (dgCatchT > 0.85f) {
      dir = B.x < VIEW_X0 + VIEW_W * 0.5f ? 1.0f : -1.0f; dgHead = dir > 0.0f ? 0.0f : 3.1415927f; dgHX = B.x - dir * DG_PAST; dgHY = B.y;
      for (int i = 0; i < DG_N; i++) { dgX[i] = dgHX; dgY[i] = dgHY; }
      dgHX += dir; dgIn = 0.0f; dgOut = 1.0f; dgTurned = 1.0f; dgCatchT = 0.0f; dgWay = 2;
    }
  } else {
    const float m = (dgOut < DG_N ? spd : 40.0f) * dt; dgHX += dir * m; dgTurned += m;
    if (dgOut < DG_N) { dgOut = min((float)DG_N, 1.0f + dgTurned / seg); dgCatchT = 0.0f; }
    else { dgCatchT += dt; B.open = 1.0f - dgEase((dgCatchT - 0.75f) / 0.45f); }
  }
  dgSpeed = spd; f.x = dgX[20]; f.y = dgY[20]; f.turnScale = dir; f.tailPhase += (0.16f + spd * 0.0020f) * step; f.phase += f.bobSpeed * step; f.effort += (0.9f - f.effort) * min(1.0f, 0.06f * step);
  if (dgWay == 2 && dgCatchT > 1.2f) { dgRiftReset(); releaseDragonAct(f); }
  return true;
}

extern bool sharkOn;
bool updateDragonAct(Fish &f, float dt, float step, float t) {
  float s = getFishScale(f);
  if (dgAct == DA_NONE) {
    dgActWait -= dt;
    if (dgActWait > 0.0f || s < 0.42f || fabsf(f.turnScale) < 0.98f || waitFront(f, dt)) return false;      // 先排到最前面，才看得清楚
    uint8_t pick = 1 + random(0, DA_BLINK - 1);
    if (dgVar(f.variant) == 4 && random(0, 100) < 60) { static const uint8_t STAR_ACT[4] = {DA_BLINK, DA_GALAXY, DA_STARS, DA_SPLIT}; pick = STAR_ACT[random(0, 4)]; if (dgVoidT <= 0.0f && random(0, 100) < 5) pick = DA_HOLE; }      // 星空龍常常表演自己的動作
    if (pick != DA_RIDE && dgLastAct != DA_RIDE && random(0, 100) < 15 && canCrabRide()) pick = DA_RIDE;   // 載螃蟹稍微常見一點
    if (gateWait <= 0.0f && random(0, 100) < 12) pick = DA_GATE;                // 魚躍龍門
    int ny0, ny1; const bool show = getNewYearShowState(ny0, ny1) != 0; if (show && pick != DA_LOOP && pick != DA_PEARL && pick != DA_LEAP) { dgActWait = 3.0f; return false; }      // 跨年倒數、煙火時只做小動作，畫面才不擠
    if (sharkOn && (pick == DA_GALAXY || pick == DA_HOLE)) { dgActWait = 2.0f; return false; }      // 鯊魚在的時候不開銀河、黑洞
    if (pick == dgLastAct || !startDragonAct(f, pick)) { dgActWait = 0.35f; return false; }     // 位置不適合，等一下換一個
  }
  dgActT += dt;
  f.noSleep = max(f.noSleep, 2.0f);
  if (dgAct == DA_BLINK) return dragonBlink(f, dt, step);
  float want = 72.0f, turn = 0.0f;                        // 想要的速度（像素／秒）、這一步轉多少
  bool  over = false;

  if (dgAct == DA_LOOP || dgAct == DA_COIL) {
    float total = (dgAct == DA_LOOP) ? 6.2831853f : 6.2831853f * 3.0f, q = dgTurned / total;
    float r = dgRad;
    if (dgAct == DA_COIL) r *= 1.0f - 0.36f * dgEase(q * 4.0f) * dgEase((1.0f - q) * 4.0f);      // 越盤越緊，最後再鬆開
    else want = 84.0f - 22.0f * fastSin(q * 3.1415927f);                                         // 翻到最高點時慢一點
    turn = min(total - dgTurned, dgSpeed * dt / r);
    dgTurned += turn;
    over = (dgTurned >= total - 0.001f);
    turn *= dgSide;
  } else {
    float gx, gy, rate = 3.3f;
    if (dgAct == DA_PEARL) {                              // 龍珠在前面畫 8 字，龍在後面追
      float cx = VIEW_X0 + VIEW_W * 0.5f, cy = WATER_SURFACE_Y + 80.0f, sg = dgWay ? 1.0f : -1.0f;
      for (int k = 0; k < 8; k++) {
        gx = cx + sg * fastSin(dgPhi + 1.2f) * 76.0f; gy = cy + fastSin((dgPhi + 1.2f) * 2.0f) * 38.0f;
        float dx = gx - dgHX, dy = gy - dgHY;
        if (dgCatch || dx * dx + dy * dy > 46.0f * 46.0f) break;
        dgPhi += 0.05f; dgTurned += 0.05f;
      }
      want = 80.0f;
      if (dgCatch == 0 && dgTurned > 9.4f) { dgCatch = 1; dgCatchT = 0.0f; }                       // 龍珠不跑了，停在原地等龍來接
      if (dgCatch) dgCatchT += dt;
      if (dgCatch == 1) {
        float dx = dgPearlX - dgMouthX, dy = dgPearlY - dgMouthY;
        gx = dgPearlX; gy = dgPearlY;
        want = 58.0f; rate = 4.4f;
        if (dx * dx + dy * dy < 7.0f * 7.0f) {            // 嘴巴碰到了：咬住
          dgCatch = 2; dgCatchT = 0.0f;
          for (int k = 0; k < 12; k++) { float a = k * 0.5235988f; spawnSparkleVel(dgPearlX, dgPearlY, fastCos(a) * 1.1f, fastSin(a) * 1.1f, DRAGON_PAL[dgVar(f.variant)][3], 3, 26.0f, false); }
          spawnHeart(dgPearlX, dgPearlY - 12.0f);
        }
      } else if (dgCatch == 2) {                          // 咬著得意地游一小段
        gx = dgHX + ((fastCos(dgHead) >= 0.0f) ? 60.0f : -60.0f); gy = WATER_SURFACE_Y + 80.0f;
        if (gx < VIEW_X0 + 30.0f || gx > VIEW_X1 - 30.0f) gx = cx;
        want = 56.0f; rate = 2.6f;
      }
      over = (dgCatch == 2 && dgCatchT > 1.8f && fabsf(fastCos(dgHead)) > 0.9f) || dgActT > 26.0f;
    } else if (dgAct == DA_LEAP) {
      gx = dgWayX[dgWay]; gy = dgWayY[dgWay];
      float dx = gx - dgHX, dy = gy - dgHY;
      float dir = (dgWayX[4] >= dgWayX[0]) ? 1.0f : -1.0f;
      if (dx * dx + dy * dy < 13.0f * 13.0f || dx * dir < 0.0f) dgWay++;
      want = (dgWay == 0) ? 60.0f : 96.0f;
      rate = 4.6f;
      over = (dgWay >= 5) || dgActT > 6.0f;
    } else if (dgAct == DA_RIDE) {
      dgLegT += dt;
      if (dgWay == 0) {                                   // 斜斜地滑下去，從螃蟹頭上掠過
        float dx = crab.x - dgHX, ad = fabsf(dx), side = (fastCos(dgHead) >= 0.0f) ? 1.0f : -1.0f;
        const float skim = DG_SKIM;
        gx = crab.x; gy = skim - constrain(ad - 14.0f, 0.0f, 90.0f) * 0.55f;
        if (dgHY < gy - 34.0f && ad < 60.0f) { gx = constrain(crab.x + side * 95.0f, VIEW_X0 + 30.0f, VIEW_X1 - 30.0f); gy = skim - 45.0f; }   // 太高又太近：先繞一圈降下去
        want = 78.0f; rate = 3.9f;
        if (!canCrabRide() && crabRide != 1) over = true;                                          // 螃蟹跑去忙別的了
        else if (crabRide == 0 && ad < 62.0f && dgHY > VIEW_Y1 - 95.0f) { crabRide = 1; crabRideT = 0.0f; crab.mode = CRAB_RIDE; crab.vx = 0.0f; }   // 螃蟹停下來，還沒發現
        if (crabRide == 1 && ad < 15.0f && dgHY > DG_SKIM - 9.0f) {
          crabRide = 2; crabRideT = 0.0f; crabFromX = crab.x;
          dgWay = 1; dgActT = 0.0f; pickRideWay();
          for (int k = 0; k < 6; k++) spawnSparkleVel(crab.x + random(-8, 9), VIEW_Y1 - 8, random(-5, 6) * 0.1f, -0.7f, {255, 240, 150}, 3, 24.0f, false);
        }
        if (dgActT > 14.0f) over = true;
      } else if (dgWay == 1) {                            // 帶著到處游
        gx = dgWayX[0]; gy = dgWayY[0];
        float dx = gx - dgHX, dy = gy - dgHY;
        if (dx * dx + dy * dy < 24.0f * 24.0f || dgLegT > 5.0f) pickRideWay();
        want = 66.0f; rate = 2.6f;
        if (dgActT < 0.55f) {                             // 剛載起來：先貼著地面滑過去，讓螃蟹跳上背，再往上游
          float ahead = dgHX + ((fastCos(dgHead) >= 0.0f) ? 60.0f : -60.0f);
          if (ahead > VIEW_X0 + 24.0f && ahead < VIEW_X1 - 24.0f) { gx = ahead; gy = DG_SKIM - 4.0f; }
        }
        if (dgActT > dgRad) { dgWay = 2; dgActT = 0.0f; }
      } else if (dgWay == 2) {                            // 游過放下的地方，背上的螃蟹剛好在上面時放開
        float side = (dgHX < crabDropX) ? 1.0f : -1.0f;
        gx = constrain(crabDropX + side * 45.0f, VIEW_X0 + 24.0f, VIEW_X1 - 24.0f); gy = WATER_SURFACE_Y + 88.0f;
        want = 58.0f; rate = 2.8f;
        if (crabRide == 3 && (fabsf(crab.x - crabDropX) < 7.0f || dgActT > 9.0f)) { dropCrab(); dgWay = 3; dgActT = 0.0f; }
      } else {
        gx = dgHX + ((fastCos(dgHead) >= 0.0f) ? 60.0f : -60.0f); gy = WATER_SURFACE_Y + 75.0f;
        if (gx < VIEW_X0 + 30.0f || gx > VIEW_X1 - 30.0f) gx = VIEW_X0 + VIEW_W * 0.5f;
        want = 48.0f; rate = 2.4f;
        over = (dgActT > 0.9f && fabsf(fastCos(dgHead)) > 0.85f) || dgActT > 4.0f;
      }
    } else if (dgAct == DA_HOLE) {                        // 流星雨聚成黑洞：先慢慢繞著中間，流星被捲進來聚成黑洞，龍用爪子抱住它、捏小、吃掉
      const float cx = VIEW_X0 + VIEW_W * 0.5f, cy = WATER_SURFACE_Y + 86.0f, S = fastCos(dgHead) >= 0.0f ? 1.0f : -1.0f, ds = getFishScale(f);
      if (dgWay == 0) {
        const float a = atan2f((dgHY - cy) * 1.55f, dgHX - cx) + dgSide * 0.62f; gx = cx + fastCos(a) * 72.0f; gy = cy + fastSin(a) * 46.0f; want = 66.0f + 40.0f * dgEase((dgActT - 1.0f) / (HOLE_END - 1.5f)); rate = 4.2f; dgHoleR = holeSize(dgActT);
        if (dgActT > HOLE_END) dgWay = 1;
      } else if (dgWay == 1) {                             // 轉進去抓黑洞
        const float dx = dgHoleX - dgHX, dy = dgHoleY - dgHY; gx = dgHoleX; gy = dgHoleY - 10.0f; want = 54.0f; rate = 5.0f; dgHoleR = holeSize(dgActT);
        if (dx * dx + dy * dy < 36.0f * 36.0f || dgActT > HOLE_END + 4.0f) { dgWay = 2; dgEatT = 0.0f; }
      } else {                                            // 抱住、一下一下捏小、吃掉
        const float was = dgEatT, e = dgEatT += dt, up = dgEase((e - 2.25f) / 0.42f), k = min(1.0f, dt * (3.0f + 14.0f * dgEase(e / 0.7f)));
        const float tx = dgMix(dgX[7], dgMouthX, up), ty = dgMix(dgY[7] + 5.0f * ds + dgHoleR * 1.38f, dgMouthY, up);      // 抱在胸前，手不用伸長
        dgHoleX += (tx - dgHoleX) * k; dgHoleY += (ty - dgHoleY) * k;
        const float r = 15.0f - 4.0f * dgEase((e - 0.55f) / 0.16f) - 4.0f * dgEase((e - 1.10f) / 0.16f) - 3.6f * dgEase((e - 1.65f) / 0.16f);      // 捏三下
        dgHoleR = r * (1.0f - dgEase((e - EAT_T + 0.12f) / 0.12f));
        gx = dgHX + S * 60.0f; gy = cy - 12.0f; want = e < EAT_T ? 13.0f : 40.0f; rate = 3.4f;
        for (int n = 0; n < 3; n++) { const float q = 0.62f + n * 0.55f; if (was < q && e >= q) for (int i = 0; i < 8; i++) { const float b = i * 0.785f + n; spawnSparkleVel(dgHoleX + fastCos(b) * r, dgHoleY + fastSin(b) * r, fastCos(b) * 1.3f, fastSin(b) * 1.3f, STAR_SPLIT[i & 1], 2, 18.0f, false); } }
        if (was < EAT_T && e >= EAT_T) dgVoidT = VOID_SEC;
        if (was < EAT_T && e >= EAT_T) for (int i = 0; i < 12; i++) { const float b = i * 0.5236f; spawnSparkleVel(dgMouthX, dgMouthY, fastCos(b) * 1.4f, fastSin(b) * 1.4f, {255, 225, 255}, 3, 24.0f, false); }
        over = (e > 4.5f && fabsf(fastCos(dgHead)) > 0.9f) || e > 7.0f;
      }
    } else if (dgAct == DA_GATE) {                        // 繞著龍門飛，看魚跳
      const float cx = gateCX(), cy = WATER_SURFACE_Y + 72.0f, a = atan2f((dgHY - cy) * 1.75f, dgHX - cx) + dgSide * 0.62f;
gx = cx + fastCos(a) * 78.0f; gy = cy + fastSin(a) * 47.0f; want = gatePh >= 4 ? 92.0f : 72.0f; rate = 4.4f;
      if (gateOrb == 0 && gatePh < 5 && gateOver() && dgHY < gateBase() - 80.0f) { gx = cx; gy = gateBase(); want = 58.0f; }      // 朝著缸底，準備丟龍珠
      else if (gateOrb == 1) want = 34.0f;
      else if (gatePh == 2 && gateFish >= 0) { const Fish &q = fishes[gateFish]; gx = q.x; gy = q.y; want = gateHelp > 0.0f ? 4.0f : 78.0f; rate = gateHelp > 0.0f ? 3.0f : 5.0f; if (gateHelp <= 0.0f) { static bool near = false; const float ex = q.x - dgHX, ey = q.y - dgHY, D = ex * ex + ey * ey, wx = cx + gateD * 26.0f, wy = max(WATER_SURFACE_Y + 26.0f, gateBase() - GATE_H - 22.0f), ux = wx - dgHX, uy = wy - dgHY;      // 太近就先回到門上方，再直直朝魚游過去
        if (D < 60.0f * 60.0f) near = true; else if (D > 112.0f * 112.0f || ux * ux + uy * uy < 400.0f) near = false; if (near) { gx = wx; gy = wy; } } }      // 游過去幫牠
      else if (gatePh == 3) { gx = cx + gateD * 80.0f; gy = gateBase() - GATE_H - 34.0f; want = 104.0f; rate = 5.0f; }      // 陪著牠一起越過門頂
      over = (gatePh == 5 && gateK <= 0.0f && fabsf(fastCos(dgHead)) > 0.9f) || dgActT > 45.0f;
    } else if (dgAct == DA_GALAXY) {                      // 繞著中間轉出銀河，圈子越繞越大；之後和飛碟繞著銀河對打
      galSteer(dt, gx, gy, want, rate);
      galFight(dt, s);
      over = (galLoseT > 4.5f && fabsf(fastCos(dgHead)) > 0.9f) || dgActT > 40.0f;
    } else if (dgAct == DA_SPLIT) {                       // 分身：分身永遠在對面。沿著中線往上游時兩條剛好疊在一起，所以從這裡分開、也回到這裡合體
      const float cx = VIEW_X0 + VIEW_W * 0.5f, low = VIEW_Y1 - 30.0f, S0 = WATER_SURFACE_Y; float off = 0.0f; for (int i = 0; i < DG_N - 4; i += 4) off = max(off, fabsf(dgX[i] - cx));
      static const int8_t WX[7] = {34, 78, 70, 0, -72, -80, -46}; const float WY[7] = {S0 + 40.0f, S0 + 66.0f, S0 + 124.0f, S0 + 92.0f, S0 + 46.0f, S0 + 104.0f, low};
      auto dust = [&](bool in) { for (int k = 0; k < 18; k++) { const int n = k * 4; const float b = k * 2.4f, c = fastCos(b), e = fastSin(b), d = in ? 24.0f : 2.0f, v = in ? -1.0f : 1.0f; spawnSparkleVel(dgX[n] + c * d, dgY[n] + e * d, c * v, e * v, k % 3 ? STAR_SPLIT[k & 1] : RGB{255, 255, 255}, 2 + (k % 3 == 0), 24.0f, false); } };      // 星辰散開，或聚回來
      want = 80.0f; rate = 4.6f; dgTurned += dt;
      const bool line = dgWay == 1 || dgWay == 11 || dgWay == 2;
      if (dgWay == 0) { gx = cx + dgSide * 48.0f; gy = low; if (fabsf(gx - dgHX) + fabsf(gy - dgHY) < 22.0f || dgTurned > 5.0f) { dgWay = 1; dgTurned = 0.0f; } }
      else if (line) {                                    // 靠到中線上，一起往上游
        gx = cx; gy = dgHY - 24.0f; rate = 5.4f; want = dgWay == 2 ? 46.0f : 66.0f;
        const bool there = off < 7.0f || dgHY < S0 + 34.0f;
        if (dgWay == 1 && there) { dgTwin = true; dust(false); dgSide = dgPhi; dgWay = 4; dgTurned = 0.0f; }
        else if (dgWay == 11 && there) { dgTwin = false; dust(true); dgWay = 2; dgTurned = 0.0f; }
        else if (dgWay == 2 && (dgSplitB <= 0.0f || dgHY < S0 + 30.0f)) { dgWay = 3; dgTurned = 0.0f; }
      } else if (dgWay == 3) { gx = dgHX + dgPhi * 60.0f; gy = S0 + 62.0f; want = 56.0f; rate = 3.6f; over = (dgSplitB <= 0.0f && dgTurned > 0.5f && fabsf(fastCos(dgHead)) > 0.9f) || dgTurned > 4.0f; }
      else {                                              // 兩條各游各的，在中間交錯一次，換到另一邊再回來
        const int n = dgWay - 4; gx = cx + dgSide * WX[n]; gy = WY[n]; const float dx = gx - dgHX, dy = gy - dgHY;
        if (dgSplitB < 0.9f) { gx = cx; gy = dgHY - 24.0f; dgTurned = 0.0f; if (dgHY < S0 + 36.0f) { gx = cx + dgSide * 60.0f; gy = S0 + 44.0f; } }
        else if (dx * dx + dy * dy < (n == 3 ? 100.0f : 300.0f) || dgTurned > 2.6f) { if (n == 3) for (int k = 0; k < 14; k++) { const float b = k * 0.4488f; spawnSparkleVel(cx, dgHY, fastCos(b) * 1.5f, fastSin(b) * 1.5f, STAR_SPLIT[k & 1], 3, 26.0f, false); } dgWay++; dgTurned = 0.0f; }
      }
    } else if (dgAct == DA_STARS) {                       // 星座：游過的地方點亮一顆顆星星，連成一條龍
      if (dgWay < 8) {
        dgStarPt(dgWay, dgStarSide, gx, gy); const float dx = gx - dgHX, dy = gy - dgHY; want = 78.0f; rate = 5.2f; dgTurned += dt;
        if (dx * dx + dy * dy < 100.0f || dgTurned > 3.0f) { for (int k = 0; k < 6; k++) { const float b = k * 1.0472f; spawnSparkleVel(gx, gy, fastCos(b) * 0.9f, fastSin(b) * 0.9f, {255, 235, 255}, 2, 20.0f, false); } dgWay++; dgTurned = 0.0f; dgCatchT = 0.0f; }
      } else {
        const float cx = VIEW_X0 + VIEW_W * 0.5f, cy = WATER_SURFACE_Y + 92.0f, a = atan2f((dgHY - cy) * 1.6f, dgHX - cx) + (fastSin(dgHead) * (dgHX - cx) >= 0.0f ? 0.6f : -0.6f); dgCatchT += dt;
        gx = cx + fastCos(a) * 78.0f; gy = cy + fastSin(a) * 48.0f; want = 46.0f; rate = 2.6f;
        over = (dgCatchT > 4.6f && fabsf(fastCos(dgHead)) > 0.9f) || dgCatchT > 9.0f;
      }
    } else {                                              // 吐息：先吸氣往後縮，再噴出去
      float dir = (fastCos(dgHead) >= 0.0f) ? 1.0f : -1.0f;
      gx = dgHX + dir * 60.0f; gy = dgHY;
      rate = 2.4f;
      want = (dgActT < 0.8f) ? 3.0f : 9.0f;
      dgBreath = dgEase((dgActT - 0.8f) / 0.25f) * dgEase((2.9f - dgActT) / 0.2f);
      if (dgActT < 0.8f && chance(2)) {                   // 吸氣：小亮點往嘴裡聚
        float a = dgFaceA + random(-9, 10) * 0.1f, d = 26.0f + random(0, 14);
        spawnSparkleVel(dgMouthX + fastCos(a) * d, dgMouthY + fastSin(a) * d, -fastCos(a) * 1.5f, -fastSin(a) * 1.5f, {255, 250, 220}, 2, 18.0f, false);
      }
      over = (dgActT >= 4.0f);                         // 等噴出去的都飛完
    }
    if (!over) turn = constrain(dgWrap(atan2f(gy - dgHY, gx - dgHX) - dgHead), -rate * dt, rate * dt);
  }
  want *= 0.4f + 0.6f * min(1.0f, s);                     // 小龍圈子小，游慢一點才不會像在打轉
  dgHead = dgWrap(dgHead + turn);
  dgSpeed += (want - dgSpeed) * min(1.0f, dt * 3.0f);
  float oldY = dgHY;
  dgHX = constrain(dgHX + fastCos(dgHead) * dgSpeed * dt, VIEW_X0 + 12.0f, VIEW_X1 - 12.0f);
  dgHY = constrain(dgHY + fastSin(dgHead) * dgSpeed * dt, VIEW_Y0 + 12.0f, VIEW_Y1 - 18.0f);
  if ((oldY - WATER_SURFACE_Y) * (dgHY - WATER_SURFACE_Y) < 0.0f) {                              // 頭穿過水面：水花
    spawnRipple(dgHX, 40.0f);
    for (int k = 0; k < 9; k++) spawnSparkleVel(dgHX + random(-10, 11), WATER_SURFACE_Y, (k - 4) * 0.22f, -0.5f - random(0, 9) * 0.1f, {215, 242, 255}, 2 + (k & 1), 26.0f, false);
  }
  if (dgAct == DA_LEAP && fabsf(dgY[30] - WATER_SURFACE_Y) < 9.0f && chance(3)) spawnRipple(dgX[30], 24.0f);

  f.x = dgX[20]; f.y = dgY[20];                           // 平常 f.x 也差不多在這一節，放開時就不會跳
  f.turnScale = constrain(asinf(constrain(fastCos(dgHead), -1.0f, 1.0f)) / 1.5707963f, -1.0f, 1.0f);
  dgArcSide   = (fastSin(dgHead) >= 0.0f) ? 1.0f : -1.0f;
  f.tailPhase += (0.16f + dgSpeed * 0.0020f) * step;
  f.phase     += f.bobSpeed * step;
  f.effort    += (0.9f - f.effort) * min(1.0f, 0.06f * step);
  if (over) {
    if (dgAct == DA_COIL) for (int k = 0; k < 12; k++) { float a = k * 0.5235988f; spawnSparkleVel(dgPearlX, dgPearlY, fastCos(a) * 1.1f, fastSin(a) * 1.1f, DRAGON_PAL[dgVar(f.variant)][3], 3, 26.0f, false); }
    releaseDragonAct(f);
  }
  return true;
}

// 龍珠：平常繞著龍轉；盤身時在圈圈中間發亮，追龍珠時在前面帶路
void updateDragonPearl(const Fish &f, float t, float s) {
  static float sx = 0.0f, sy = 0.0f;
  static bool  wasLead = false;
  float hx = 0.0f, hy = 0.0f; const bool held = gatePearl(hx, hy);
  bool lead = (dgAct == DA_COIL || dgAct == DA_PEARL || held);
  if (wasLead && !lead) dgOrbit = atan2f((sy - f.y) * 40.0f, (sx - f.x) * 18.0f);                  // 從龍珠現在的位置接著繞，不會飛越整條龍
  wasLead = lead;
  dgOrbit = dgWrap(dgOrbit + 1.8f * gFrameScale / REF_FPS);
  float ox = f.x + fastCos(dgOrbit) * 40.0f * s, oy = f.y + fastSin(dgOrbit) * 18.0f * s, gx = ox, gy = oy;
  if (dgAct == DA_COIL) { gx = dgHX - fastSin(dgHead) * dgRad * dgSide * 0.72f; gy = dgHY + fastCos(dgHead) * dgRad * dgSide * 0.72f; }
  else if (dgAct == DA_PEARL && dgCatch == 2) { gx = dgMouthX; gy = dgMouthY; }                    // 咬在嘴裡
  else if (dgAct == DA_PEARL) { gx = VIEW_X0 + VIEW_W * 0.5f + (dgWay ? 1.0f : -1.0f) * fastSin(dgPhi + 1.2f) * 76.0f; gy = WATER_SURFACE_Y + 80.0f + fastSin((dgPhi + 1.2f) * 2.0f) * 38.0f; }
  if (held) { gx = hx; gy = hy; }
  float k = min(1.0f, 0.09f * gFrameScale);
  dgPearlB += ((lead ? 1.0f : 0.0f) - dgPearlB) * k;
  if (dgPearlB < 0.02f && !lead) dgPearlB = 0.0f;
  if (fabsf(gx - sx) + fabsf(gy - sy) > 170.0f) { sx = gx; sy = gy; }                                // 第一次出現：直接放好
  float fk = min(1.0f, ((lead && dgCatch == 2) ? 0.60f : lead ? 0.22f : 0.08f + 0.92f * (1.0f - dgPearlB) * (1.0f - dgPearlB)) * gFrameScale);
  if (held) fk = 1.0f;
  sx += (gx - sx) * fk; sy += (gy - sy) * fk;
  dgPearlX = sx; dgPearlY = sy;
}

// 吐息，每種龍屬性不同：金龍吐光束、白龍吐冰霜、紅龍吐火、藍龍吐雷、星空龍吐星河
const float BREATH_STOP = 2.1f;                           // 噴幾秒就停，之後只剩已經噴出去的在飛
// 粒子一顆一顆從嘴裡轉著圈噴出來：圈越轉越大、越遠越淡，最後一批飛完就散了
static void drawStarBreath(float t, float s) {
  const float T = breathClock(); if (T <= 0.0f) return;
  const float ca = fastCos(dgFaceA), sa = fastSin(dgFaceA), mx = dgMouthX, my = dgMouthY, LIFE = 0.85f, EVERY = 0.0135f, STOP = dgAct == DA_GALAXY ? GAL_STOP : BREATH_STOP;
  auto C = [&](float r, float g, float b, float m) { m = constrain(m, 0.0f, 1.0f); return canvas.color565((uint8_t)(r * m), (uint8_t)(g * m), (uint8_t)(b * m)); };
  auto plus = [&](int x, int y, int z, uint16_t c) { cvHLine(x - z, y, z * 2 + 1, c); cvVLine(x, y - z, z * 2 + 1, c); };
  static const RGB H[3] = {{150, 80, 255}, {255, 100, 205}, {80, 215, 255}};
  const int first = max(0, (int)((T - LIFE) / EVERY) + 1), last = (int)(min(T, STOP) / EVERY);
  for (int pass = 0; pass < 2; pass++) for (int k = first; k <= last; k++) {      // 繞到後面的先畫，再畫前面的
    const float u = (T - k * EVERY) / LIFE; if (u <= 0.0f || u >= 1.0f) continue;
    const uint32_t h = (uint32_t)(k + 7) * 2654435761u; const bool loose = k % 7 == 6;      // 每七顆有一顆不跟隊，散在旁邊
    const float a = (k & 1) * 3.1416f - k * EVERY * 8.5f + u * 5.5f, dep = fastCos(a), R = (2.5f + 17.5f * u * (1.5f - 0.5f * u)) * s * (loose ? 0.4f + (h >> 28) * 0.07f : 1.0f); if ((dep >= 0.0f) != (pass == 1)) continue;
    const float w = fastSin(a) * R, d = (4.0f + 72.0f * u * (1.25f - 0.25f * u)) * s + dep * R * 0.42f, near = 0.70f + 0.30f * dep, m = min(1.0f, (1.0f - u) * 3.0f) * near;
    int x = (int)(mx + ca * d - sa * w), y = (int)(my + sa * d + ca * w);
    const RGB &c = H[k % 3]; const float tw = 0.7f + 0.3f * fastSin(t * 9.0f + k * 1.7f); const uint16_t q = C(c.r, c.g, c.b, m * tw * 1.2f); if (k % 5 < 2) { plus(x, y, dep > 0.2f ? 3 : 2, q); cvFillRect(x - 1, y - 1, 3, 3, q); cvPixel(x, y, C(255, 255, 255, m)); } else cvFillRect(x, y, dep > 0.0f ? 3 : 2, dep > 0.0f ? 3 : 2, q);      // 星星、星塵
  }
  const float g = dgEase(T / 0.2f) * dgEase((STOP + 0.15f - T) / 0.2f); if (g > 0.05f) { const RGB &c = H[1]; cvFillCircle((int)mx, (int)my, max(1, (int)(3.0f * s * g)), C(c.r, c.g, c.b, 1)); cvFillCircle((int)mx, (int)my, max(0, (int)(1.6f * s * g)), TFT_WHITE); }
}

static void breathBolt(float x, float y, float a, float len, int seed, float s, uint16_t glowC, uint16_t core, int depth) {
  const int N = depth ? 4 : 8; float px = x, py = y; const float ca = fastCos(a), sa = fastSin(a);
  for (int k = 1; k <= N; k++) {
    const float u = k / (float)N, j = (float)(((seed * 31 + k * 57) * 1103 >> 3) % 17 - 8) * 0.9f * s * (0.35f + u), nx = x + ca * len * u - sa * j, ny = y + sa * len * u + ca * j;
    cvLine((int)px, (int)py - 1, (int)nx, (int)ny - 1, glowC); cvLine((int)px, (int)py + 1, (int)nx, (int)ny + 1, glowC); cvLine((int)px - 1, (int)py, (int)nx - 1, (int)ny, glowC); cvLine((int)px, (int)py, (int)nx, (int)ny, core);
    if (!depth && (k == 3 || k == 5)) breathBolt(nx, ny, a + (((seed + k) & 1) ? 0.75f : -0.75f), len * 0.34f, seed + k * 7, s, glowC, glowC, 1);
    px = nx; py = ny;
  }
}
void drawDragonBreath(const Fish &f, float t, float s) {
  const float T = breathClock(); if (T <= 0.0f) return;
  if (dgVar(f.variant) == 4) { drawStarBreath(t, s); return; }
  const float B = dgEase(T / 0.25f), off = max(0.0f, T - BREATH_STOP), fly = min(1.0f, off / 0.45f);      // fly：停止噴之後，已經噴出去的飛走多少
  auto live = [&](float u, float rate) { const float born = T - u / rate; return born >= 0.0f && born <= BREATH_STOP; };      // 這一顆噴出來的時候，嘴巴還在噴嗎；停了就不再有新的，舊的繼續飛
  const float ca = fastCos(dgFaceA), sa = fastSin(dgFaceA), mx = dgMouthX, my = dgMouthY;
  auto C = [&](float r, float g, float b, float m) { m = constrain(m, 0.0f, 1.0f); return canvas.color565((uint8_t)(r * m), (uint8_t)(g * m), (uint8_t)(b * m)); };
  switch (dgVar(f.variant)) {
    case 0: {                                             // 光：一道金色光束，外面套著一圈圈往前擴散的光環
      const float len = 68.0f * s, fl = 0.9f + 0.1f * fastSin(t * 21.0f);
      for (int back = 1; back >= 0; back--) {             // 光環：後半圈在光束後面，前半圈在前面
        if (!back) for (int pass = 0; pass < 4; pass++) { static const RGB H[4] = {{118, 58, 0}, {236, 148, 12}, {255, 222, 92}, {255, 255, 236}}; const float hw0 = (4.2f - pass * 1.15f) * s * fl, grow = (3.6f - pass * 0.9f) * s; for (int k = 0; k <= 34; k++) { const float v = k / 34.0f, u = v + fly * 0.9f; if (v > B || (fly > 0.0f && u > 1.35f) || fly >= 1.0f) continue; const float thin = min(1.0f, (k + 1) * 0.12f + (fly > 0.0f ? 0.0f : 1.0f)) * (1.0f - fly * fly); cvFillCircle((int)(mx + ca * (2 + len * u)), (int)(my + sa * (2 + len * u)), max(0, (int)((hw0 + grow * v - (v > 0.9f ? (v - 0.9f) * 40 * s : 0)) * thin)), C(H[pass].r, H[pass].g, H[pass].b, 1.0f - 0.75f * fly)); } }
        for (int k = 0; k < 4; k++) {
          const float u = fmodf(k * 0.25f + t * 1.25f, 1.0f), d = 6 + len * u, R = (6 + 12 * u) * s, m = min(1.0f, u * 6) * min(1.0f, (1 - u) * 2.4f), cx = mx + ca * d, cy = my + sa * d; if (!live(u, 1.25f)) continue; const uint16_t c = C(255, 214, 90, m * (back ? 0.6f : 1.0f)); float px = 0, py = 0;
          for (int j = 0; j <= 8; j++) { const float a = j * 0.3927f + (back ? 3.1416f : 0), o = fastCos(a) * R, w = fastSin(a) * R * 0.30f, x = cx - sa * o + ca * w, y = cy + ca * o + sa * w; if (j) { cvLine((int)px, (int)py, (int)x, (int)y, c); if (!back) cvLine((int)px + 1, (int)py, (int)x + 1, (int)y, c); } px = x; py = y; }
        }
      }
      for (int k = 0; k < 10; k++) { const float u = fmodf(k * 0.1f + t * 1.4f, 1.0f), w = (k * 29 % 21 - 10) * 1.5f * s, d = 10 + len * 1.12f * u, m = fastSin(u * 3.1416f); if (!live(u, 1.4f)) continue; const int x = (int)(mx + ca * d - sa * w), y = (int)(my + sa * d + ca * w), z = m > 0.6f ? 2 : 1; const uint16_t c = C(255, 240, 160, m); cvHLine(x - z, y, z * 2 + 1, c); cvVLine(x, y - z, z * 2 + 1, c); }
      } break;
    case 1: {                                             // 冰：一片寒霧越散越開，裡面是雪花和冰錐
      const float len = 64.0f * s;
      for (int k = 21; k >= 0; k--) {
        const float u = fmodf(k / 22.0f + t * 1.1f, 1.0f), w = fastSin(k * 2.4f + t * 1.6f) * (2 + 17 * u) * s, d = 3 + len * u; if (!live(u, 1.1f)) continue; const int r = max(1, (int)((1.5f + 6.0f * u) * s ));
        const float m = (1 - u) * 0.75f + 0.10f; canvas.fillCircle((int)(mx + ca * d - sa * w), (int)(my + sa * d + ca * w), r, u < 0.25f ? C(236, 250, 255, 1) : C(120, 190, 240, m));
      }
      for (int k = 0; k < 7; k++) {                       // 冰錐
        const float u = fmodf(k * 0.143f + t * 1.7f, 1.0f), a = dgFaceA + (k * 5 % 7 - 3) * 0.13f, d = 6 + len * 1.08f * u, L = (5 + k % 3 * 2) * s, c2 = fastCos(a), s2 = fastSin(a); if (!live(u, 1.7f)) continue; const int x = (int)(mx + c2 * d), y = (int)(my + s2 * d);
        if (u < 0.93f) { cvLine(x, y, (int)(x + c2 * L), (int)(y + s2 * L), TFT_WHITE); cvLine(x, y + 1, (int)(x + c2 * L * 0.7f), (int)(y + s2 * L * 0.7f) + 1, C(110, 206, 255, 1)); cvLine(x, y - 1, (int)(x + c2 * L * 0.7f), (int)(y + s2 * L * 0.7f) - 1, C(190, 236, 255, 1)); }
      }
      for (int k = 0; k < 12; k++) {                      // 雪花邊飛邊往下飄
        const float u = fmodf(k * 0.0833f + t * 0.95f, 1.0f), w = (k * 37 % 25 - 12) * 1.9f * u * s, d = 8 + len * 1.15f * u, m = min(1.0f, (1 - u) * 3); if (!live(u, 0.95f)) continue; const int x = (int)(mx + ca * d - sa * w), y = (int)(my + sa * d + ca * w + 9 * u * u), z = 1 + k % 3; const uint16_t c = C(236, 250, 255, m);
        cvHLine(x - z, y, z * 2 + 1, c); cvVLine(x, y - z, z * 2 + 1, c); if (z > 1) { cvPixel(x - 1, y - 1, c); cvPixel(x + 1, y + 1, c); cvPixel(x + 1, y - 1, c); cvPixel(x - 1, y + 1, c); }
      }
      } break;
    case 2: {                                             // 火：火舌翻滾，白 → 黃 → 橘 → 紅，火星往上飛
      const float len = 60.0f * s; static const RGB H[5] = {{255, 255, 226}, {255, 226, 84}, {255, 134, 22}, {214, 36, 16}, {70, 14, 20}};
      for (int k = 29; k >= 0; k--) {
        const float u = fmodf(k / 30.0f + t * 1.9f, 1.0f), w = fastSin(t * 9.0f + k * 2.4f) * (1.0f + 13.0f * u) * s, d = 3 + len * u, q = u * 3.99f; if (!live(u, 1.9f)) continue; const int g = (int)q; const float m = q - g; const RGB &a = H[g], &b = H[g + 1];
        const int x = (int)(mx + ca * d - sa * w), y = (int)(my + sa * d + ca * w - u * u * 9 * s), r = max(1, (int)((1.6f + 7.2f * u * (1.25f - u)) * s  + 0.5f)); const uint16_t c = C(a.r + (b.r - a.r) * m, a.g + (b.g - a.g) * m, a.b + (b.b - a.b) * m, 1);
        canvas.fillCircle(x, y, r, c); if (u > 0.3f && r > 2) canvas.fillTriangle(x - r, y, x + r, y, x + (int)(ca * r), y - r * 2, c);      // 火舌的尖
      }
      for (int k = 0; k < 10; k++) { const float u = fmodf(k * 0.1f + t * 1.2f, 1.0f), w = (k * 29 % 21 - 10) * u * s, d = 8 + len * u; if (!live(u, 1.2f)) continue; cvFillRect((int)(mx + ca * d - sa * w), (int)(my + sa * d + ca * w - 26 * u * u), 1 + (u < 0.5f), 1 + (u < 0.5f), C(255, 200 - 110 * u, 50, 1.3f - u)); }
      } break;
    case 3: {                                            // 雷：三道藍白閃電，不停換形狀，尾端爆出火花
      const int beat = (int)(t * 15.0f); const float len = 66.0f * s;
      if (fly < 1.0f) for (int k = 0; k < 3; k++) { const float an = dgFaceA + (k - 1) * 0.30f, d = len * 0.85f * fly, m = 1.0f - 0.8f * fly; breathBolt(mx + fastCos(an) * d, my + fastSin(an) * d, an, len * (k == 1 ? 1.0f : 0.80f) * B * (1.0f - 0.65f * fly), beat * 5 + k * 11, s, ((beat + k) & 3) ? C(40, 110, 255, m) : C(110, 190, 255, m), C(255, 255, 255, m), 0); }
      for (int k = 0; k < 9; k++) { const float u = fmodf(t * 2.3f + k * 0.111f, 1.0f), an = (k - 4) * 0.12f, d = len * (0.35f + 0.75f * u); if (!live(u, 2.3f)) continue; const int x = (int)(mx + (ca - sa * an) * d), y = (int)(my + (sa + ca * an) * d), z = 1 + (int)(3 * (1 - u)); const uint16_t c = C(170, 226, 255, 1.2f - u); cvHLine(x - z, y, z * 2 + 1, c); cvVLine(x, y - z, z * 2 + 1, c); }
      if (off <= 0.0f) { cvFillCircle((int)mx, (int)my, max(2, (int)((3.5f + (beat & 1)) * s * B)), C(90, 180, 255, 1)); cvFillCircle((int)mx, (int)my, max(1, (int)(2.2f * s * B)), TFT_WHITE); }
      } break;
    default: break;
  }
}

// ================= 神龍飛昇的龍捲風 =================
float dgSwirlA[MAX_FISH];                                 // 被捲進去的魚現在轉到哪裡
const Fish *tornadoDragon() { for (const auto &f : fishes) if (f.active && f.dying && f.species == SP_DRAGON && dgVar(f.variant) != 4 && f.dyingProgress > 0.56f) return &f; return nullptr; }
static float tornadoR(float y) { const float h = constrain((VIEW_Y1 - 8 - y) / (float)(VIEW_Y1 - 8 - VIEW_Y0), 0.0f, 1.0f); return 9.0f + 50.0f * h * (0.55f + 0.45f * h); }      // 下面細、上面粗
static float tornadoX(float y, float t) { const float h = (VIEW_Y1 - 8 - y) / (float)(VIEW_Y1 - 8 - VIEW_Y0); return VIEW_X0 + VIEW_W * 0.5f + fastSin(t * 1.6f + h * 3.6f) * 7.0f * (1 - 0.5f * h); }
static void drawTornado(const RGB *P, float p, float t, bool front) {
  const float A = dgEase((p - 0.50f) / 0.14f) * (1.0f - dgEase((p - 0.94f) / 0.06f)); if (A < 0.03f) return;
  const int bot = VIEW_Y1 - 8, top = VIEW_Y0 + 2, reach = bot - (int)((bot - top) * min(1.0f, A * 1.25f));      // 從地面往上長
  auto C = [&](float m, float wh) { return canvas.color565((uint8_t)((P[3].r + (255 - P[3].r) * wh) * m * 0.92f), (uint8_t)((P[3].g + (255 - P[3].g) * wh) * m * 0.95f), (uint8_t)((P[3].b * 0.5f + 127.5f) * m)); };
  uint16_t hz[33]; if (!front) for (int k = 0; k <= 32; k++) hz[k] = C(0.10f * A + 0.05f * A * (k - 16) / 16.0f, 0);
  if (!front) for (int y = bot; y >= reach; y -= 2) {       // 中間淡淡的水氣，只補在空的地方
    const float r = tornadoR(y) * (0.94f + 0.06f * fastSin(y * 0.35f + t * 9)), x = tornadoX(y, t); backBox((int)(x - r), y, (int)(r * 2), 2, hz[16 + (int)(fastSin(y * 0.16f + t * 12) * 16.0f)]);
  }
  uint16_t tc[9]; for (int j = 0; j <= 8; j++) tc[j] = C(A * (1 - j * 0.10f) * (front ? 1.0f : 0.6f), j < 3 ? 0.65f : 0.1f);
  for (int i = 0; i < 17; i++) {                            // 一圈圈旋轉的水流；繞到後面的先畫
    const float y0 = bot - (bot - top) * (i + fmodf(t * 1.5f, 1.0f)) / 17.0f; if (y0 < reach) break; const float r = tornadoR(y0), x0 = tornadoX(y0, t), sp = t * (9.0f - 0.18f * i) + i * 1.9f;
    for (int k = 0; k < 2; k++) { float px = 0, py = 0; bool was = false;
      for (int j = 0; j <= 8; j++) { const float a = sp + k * 3.1416f - j * 0.26f, sn = fastSin(a), x = x0 + fastCos(a) * r, y = y0 + sn * r * 0.24f; const bool here = (sn >= 0) == front; if (j && (here || was)) { const uint16_t c = tc[j]; cvLine((int)px, (int)py, (int)x, (int)y, c); if (j < 5) cvLine((int)px, (int)py + 1, (int)x, (int)y + 1, c); } px = x; py = y; was = here; }
    }
  }
  if (front) drawWaterWhirl(t, true);
  if (front) for (int k = 0; k < 14; k++) {                 // 地上捲起來的沙和水珠
    const float u = fmodf(t * 0.8f + k * 0.0714f, 1.0f), a = t * 6 + k * 2.4f, r = tornadoR(bot - u * 60) + 6 + 10 * (1 - u); const int x = (int)(tornadoX(bot, t) + fastCos(a) * r), y = (int)(bot + 2 - u * 58 + fastSin(a) * r * 0.24f); const float m = A * (1 - u); cvFillRect(x, y, 2, 2, k & 1 ? canvas.color565((uint8_t)(214 * m), (uint8_t)(184 * m), (uint8_t)(120 * m)) : C(m, 0.7f));
  }
}
// 被龍捲風捲著轉的魚
static void swirlFish(Fish &f, int idx, float p, float cx, float t, float step) {
  static float hold[MAX_FISH];
  int rank = 0, n = 0; for (int i = 0; i < MAX_FISH; i++) if (fishes[i].active && !fishes[i].dying && !fishes[i].corpse) { if (i < idx) rank++; n++; }
  if (p < 0.575f && hold[idx] <= 0.0f) { hold[idx] = 1.0f; dgSwirlA[idx] = atan2f((f.y - (VIEW_Y0 + VIEW_H * 0.5f)) * 2.0f, f.x - cx); }
  if (p > 0.60f) hold[idx] = 0.0f;
  const float dt = step / 50.0f, in = dgEase((p - 0.56f) / 0.10f), out = dgEase((p - 0.93f) / 0.07f), w = (0.6f + 3.4f * in) * (1 - 0.80f * out);
  dgSwirlA[idx] = dgWrap(dgSwirlA[idx] + w * dt);
  const float a = dgSwirlA[idx], lift = 10 * fastSin(t * 1.7f + idx * 2.1f), y0 = VIEW_Y1 - 56 - (VIEW_Y1 - 56 - WATER_SURFACE_Y - 34) * (n > 1 ? rank / (float)(n - 1) : 0.6f) + lift, r = min(tornadoR(y0) + 22.0f, 90.0f);
  const float tx = tornadoX(y0, t) + fastCos(a) * r, ty = y0 + fastSin(a) * r * 0.22f, k = min(1.0f, (0.03f + 0.17f * in) * step);
  f.x = constrain(f.x + (tx - f.x) * k, (float)(VIEW_X0 + 14), (float)(VIEW_X1 - 14)); f.y = constrain(f.y + (ty - f.y) * k, WATER_SURFACE_Y + 18.0f, (float)(VIEW_Y1 - 22));
  const float face = -fastSin(a) * 1.35f, wt = constrain(face, -1.0f, 1.0f); f.turnScale += (wt - f.turnScale) * min(1.0f, (0.05f + 0.20f * in) * step); f.targetVx = f.turnScale >= 0 ? 0.6f : -0.6f;
  f.vx = -fastSin(a) * r * w / 50.0f * 0.6f; f.effort += (1.0f - f.effort) * min(1.0f, 0.1f * step); f.tailPhase += 0.44f * step; f.baseY = f.depthGoal = constrain(f.y, WATER_SURFACE_Y + 24.0f, (float)(VIEW_Y1 - 48));
  if (in > 0.6f && chance(26)) spawnBubbleAt(f.x, f.y - 8, true);
}

// 告別盤身時轉到第幾弧度（越轉越快）
float dgDieSpin(float p) {
  float q = constrain((p - 0.40f) / 0.60f, 0.0f, 1.0f);
  return (q * 2.0f + q * q * 3.2f) * 6.2831853f;
}

void drawDragon(const Fish &f, float t, float bright) {
  const q16 bri = bright, FX = f.x, FY = f.y;
  q16 s  = getFishScale(f);
  q16 dp = f.dying && dgVar(f.variant) != 4 ? q16(f.dyingProgress) : q16(0);      // 星空龍不盤身，走裂縫

  // 死亡演出（4階段）：歸中告別 → 魚群送別 → 轉圈盤起來蓄力 → 在龍捲風裡 3D 螺旋飛昇
  q16 coil    = f.dying ? dgEase((dp - 0.40f) * q16(1.0f / 0.16f)) : q16(0);
  q16 tighten = f.dying ? dgEase((dp - 0.48f) * q16(1.0f / 0.22f)) : q16(0);
  q16 rise    = f.dying ? dgEase((dp - 0.68f) * q16(1.0f / 0.10f)) : q16(0);
  q16 spin    = f.dying ? q16(dgDieSpin(f.dyingProgress) + dgDieOff) : q16(0);

  const RGB *P = DRAGON_PAL[dgVar(f.variant)]; const float hungry = getHungryT(f);
  auto c = [&](int k) {
    const RGB q = hungry > 0.01f ? hungryRGB(P[k], hungry) : P[k];
    return canvas.color565((uint8_t)(q.r * bri), (uint8_t)(q.g * bri), (uint8_t)(q.b * bri));
  };
  uint16_t cOut = c(0), cO = c(1), cY = c(2), cL = c(3), cB = c(4), cF = c(5), cR = c(6), cH = c(7);
  uint16_t cW = TFT_WHITE;

  const int N = DG_N;
  static bool  dgInit = false;
  const bool vo = dgVoidT > 0.0f && dgVar(f.variant) == 4;  // 黑洞形態
  static uint8_t vk[DG_N];
  const int rimT = 4096 - (int)(fmodf(t, 64.0f) * 16.0f), hv = vo ? voidAt(-6) : 0;
  if (vo) for (int i = 0; i < DG_N; i++) vk[i] = (uint8_t)voidAt(i);
  const uint16_t vBody = canvas.color565(10, 4, 26);
  auto rim = [&](uint16_t base, int i) { return vo ? mixCol(base, voidRim(i + rimT), vk[constrain(i, 0, DG_N - 1)]) : base; };      // 光沿著身體流
  auto toV = [&](uint16_t base, uint8_t r, uint8_t g, uint8_t b, int k) { return k ? mixCol(base, canvas.color565(r, g, b), k) : base; };

  int dir = (f.turnScale < 0.0f) ? -1 : 1;
  q16 segLen = 0.98f * s;

  q16 w = qAng(f.tailPhase * 0.25f);       // 用魚自己的相位：睡著／醒來時波浪只會變慢，不會跳一下

  // 龍頭目標位置：掉頭時繞一個半圓（往空間比較大的那邊），身體再沿著同一條路跟過去
  static q16 dgRoll = 1.0f;
  const bool dead = f.corpse;
  bool acting = (dead || dgAct != DA_NONE || (f.dying && f.dyingProgress > 0.0f));            // 頭的位置由動作（或告別演出）決定
  q16 turnA = constrain(f.turnScale, -1.0f, 1.0f) * 1.5707f;
  if (!acting && fabsf(f.turnScale) > 0.98f) dgArcSide = (f.y < (WATER_SURFACE_Y + VIEW_Y1) * 0.5f) ? 1.0f : -1.0f;
  q16 headTargetX = f.x + fastSin(turnA) * 20.0f * s;
  q16 headTargetY = f.y + fastCos(turnA) * 27.0f * s * dgArcSide;
  if (acting) { headTargetX = dead ? dgX[0] : dgHX; headTargetY = dead ? dgY[0] : dgHY; }
  // 擺動跟著實際移動的速度：真的在游（含掉頭）才擺，停下來整條就靜止，再游時慢慢擺起來
  static q16 dgSwim = 0.0f, dgLastHX = 0.0f, dgLastHY = 0.0f;
  {
    q16 mx = headTargetX - dgLastHX, my = headTargetY - dgLastHY;
    q16 moved = qLen(mx, my) / q16(max(0.2f, gFrameScale));
    dgLastHX = headTargetX; dgLastHY = headTargetY;
    q16 goal = dead ? q16(0) : f.dying ? q16(1) : constrain((moved - 0.10f) * q16(1.0f / 0.35f), q16(0), q16(1));
    dgSwim += (goal - dgSwim) * min(1.0f, 0.08f * gFrameScale);
    if (goal == 0.0f && dgSwim < 0.02f) dgSwim = 0.0f;
  }
  if (!acting) headTargetY += fastSin(w) * 4.5f * dgSwim * s;
  q16 finSway = 0.45f + 0.55f * dgSwim;                 // 停住時身體不動，但鰭、火焰、鬃毛和鬍鬚還是在水裡輕輕飄

  q16 gX[DG_N], gY[DG_N];                                 // 每一節的位置，算完再存回去
  for (int i = 0; i < DG_N; i++) { gX[i] = dgX[i]; gY[i] = dgY[i]; }
  bool born = dgFresh; dgFresh = false;
  if (!dgInit || born || fabsf(gX[0] - headTargetX) > 70.0f || fabsf(gY[0] - headTargetY) > 70.0f) {
    for (int i = 0; i < N; i++) {
      gX[i] = headTargetX - dir * i * segLen;
      gY[i] = headTargetY + fastSin(i * 0.14f) * 3.0f * s;
    }
    dgInit = true;
    dgRoll = dir;
  }

  // 頭→身→尾 鏈條追蹤更新（每節嚴格跟隨前一節，自然形成蛇形迴轉）
  if (!dead) {
    q16 follow = acting ? 1.0f : min(1.0f, 0.17f * gFrameScale);
    const q16 one = acting ? 0.0f : max(napK, lazyK), mvX = (headTargetX - gX[0]) * follow, mvY = (headTargetY - gY[0]) * follow;      // 停下來時整條一起動，不是只有頭在動
    gX[0] += mvX; gY[0] += mvY;
    if (one > 0.0f) for (int i = 1; i < N; i++) { gX[i] += mvX * one; gY[i] += mvY * one; }
    const q16 soft = 0.35f * (1.0f - one);
    for (int i = 1; i < N && i <= (int)dgIn; i++) { gX[i] = gX[0]; gY[i] = gY[0]; }      // 已經進了裂縫的部分收在裂縫裡
    for (int i = 1; i < N; i++) {
      q16 dx = gX[i] - gX[i - 1];
      q16 dy = gY[i] - gY[i - 1];
      q16 d  = qLen(dx, dy);
      if (d > 0.001f) {
        q16 k = segLen / d;
        gX[i] = gX[i - 1] + dx * k;
        gY[i] = gY[i - 1] + dy * k;
      }
    }
    for (int i = 1; i < N - 1; i++) {                    // 把急彎稍微撫平，身體是圓弧不是折角
      gX[i] += ((gX[i - 1] + gX[i + 1]) * 0.5f - gX[i]) * soft;
      gY[i] += ((gY[i - 1] + gY[i + 1]) * 0.5f - gY[i]) * soft;
    }
  }

  if (dgInRift()) for (int i = 1; i < N; i++) {
    if (i <= (int)dgIn) { gX[i] = gX[0]; gY[i] = gY[0]; }
    else if (i >= (int)dgOut) { const float d = dgRift[1].x < VIEW_X0 + VIEW_W * 0.5f ? 1.0f : -1.0f; gX[i] = dgRift[1].x - d * DG_PAST; gY[i] = dgRift[1].y; }
  }
  for (int i = 0; i < DG_N; i++) { dgX[i] = gX[i].f(); dgY[i] = gY[i].f(); }

  if (dgIn >= DG_N - 1) return;                           // 整條都在裂縫裡，不用畫
  DgSeam seam(f);                                         // 穿裂縫時，中線後面的部分不畫
  splitUpdate(t);
  DgSplit split(f);                                       // 分身
  // 神龍的睡姿：頭先繞圈，身體沿著頭走過的路一節一節跟上；醒來時頭往前游，身體一節一節從圈子裡被帶出來
  static float napX[DG_N], napY[DG_N], napHX = 0.0f, napHY = 0.0f;
  const bool resting = !f.dying && !dead && !acting; const float nk = resting ? min(1.0f, napK) : 0.0f, lz = resting ? lazyK * 0.45f : 0.0f, nap1 = nk > 0.0f || lz > 0.005f ? 1.0f : 0.0f;
  if (nap1 > 0.0f) {
    const bool leave = napOut && nk < 1.0f; const float E = leave ? (1.0f - nk) * (1.0f - nk) : 0.0f, go = napOut ? 1.0f - E : nk * nk * (3.0f - 2.0f * nk);
    const float br = fastSin(fmodf(t, 628.3185f) * 1.3f), sg = dir > 0 ? 1.0f : -1.0f, puff = 1.0f + 0.035f * br * go;
    auto bend = [](float q) { return q * (8.6f - 1.5f * q); };      // 盤好時，離頭 q 的地方總共彎了多少
    float x = 0, y = 0, mx = 0, my = 0, ox = 0, oy = 0;
    for (int i = 0; i < N; i++) {
      napX[i] = x; napY[i] = y; mx += x; my += y; ox += gX[i].f(); oy += gY[i].f(); if (i == N - 1) break;
      const float u = i * (1.0f / (N - 1)), dx = (gX[i + 1] - gX[i]).f(), dy = (gY[i + 1] - gY[i]).f(), in = napOut ? max(0.0f, u - E) : max(0.0f, go - u);      // 這一節在圈子裡走了多遠
      const float k = napOut ? min(1.0f, in * 10.0f + max(0.0f, 1.0f - E * 8.0f)) : go, len = (1.0f + 0.75f * (napOut ? k : min(1.0f, in * 4.0f + max(0.0f, go * 4.0f - 3.0f)))) * puff;
      const float a = sg * ((napOut ? -bend(in) : 7.1f - bend(1.0f - in) - 0.8168f * go) - (0.62f * fastSin(6.0f * u - 0.35f) + (u > 0.6f ? (u - 0.6f) * 2.7f : 0.0f) - 0.14f) * lz);      // 休息時只有微微的 S 形
      const float c = cosf(a), n = sinf(a); x += (dx * c - dy * n) * len; y += (dx * n + dy * c) * len * (1.0f - 0.42f * k) + 9.0f / (N - 1) * k;
    }
    const float px = leave ? gX[0].f() + napHX * (1.0f - E) : (ox - mx) / N, py = leave ? gY[0].f() + napHY * (1.0f - E) : (oy - my) / N + br * 1.1f * max(go, lz);      // 游出來時圈子留在原地
    for (int i = 0; i < N; i++) { napX[i] += px; napY[i] += py; }
    if (napOut && !leave) { napHX = napX[0] - gX[0].f(); napHY = napY[0] - gY[0].f(); napD = max(10.0f, min((N - 1) * segLen.f() + napHX * sg, sg > 0.0f ? VIEW_X1 - 14 - f.x : f.x - VIEW_X0 - 14)); }
  }
  q16 bx[N], by[N], br[N];
  for (int i = 0; i < N; i++) {
    q16 u = i * q16(1.0f / (N - 1));
    q16 x = nap1 > 0.0f ? q16(napX[i]) : gX[i];
    q16 y = nap1 > 0.0f ? q16(napY[i]) : gY[i];
    {
      // 波浪從頸部一路傳到尾巴、越後面擺得越大；方向永遠垂直於身體，直游或轉彎都像蛇在扭
      int   a  = max(0, i - 2), b = min(N - 1, i + 2);
      q16 tx = gX[a] - gX[b], ty = gY[a] - gY[b];
      q16 tl = qLen(tx, ty) + 0.001f;
      q16 wv = fastSin(w - u * 9.5f) * (0.6f + u * 5.4f) * (f.sleeping ? 0.4f : 1.0f) * dgSwim * (1.0f - coil) * s;
      wv /= tl;
      x -= ty * wv;
      y += tx * wv;
    }
    if (f.dying) {
      if (coil > 0.0f) {
        q16 aCoil   = dgDieDir * (spin - u * 5.8f);
        q16 coilRad = (dgMix(31.0f, 21.0f, tighten) - u * 5.5f) * s;
        x = dgMix(x, FX + fastCos(aCoil) * coilRad, coil);
        y = dgMix(y, FY + fastSin(aCoil) * (coilRad * dgMix(0.88f, 0.52f, tighten)), coil);
      }
      if (rise > 0.0f) {
        q16 aHelix   = dgDieDir * (spin - u * 8.8f);
        q16 helixRad = (20.0f - u * 6.5f) * s;
        x = dgMix(x, FX + fastCos(aHelix) * helixRad, rise);
        y = dgMix(y, FY + (u * 82.0f - 24.0f + fastSin(aHelix) * 7.5f) * s, rise);
      }
    }
    bx[i] = x; by[i] = y;
    br[i] = max(q16(0.8f), (u < 0.25f ? 2.8f + u * 4.8f : (u < 0.55f ? q16(4) : 4.0f - (u - 0.55f) * 7.0f)) * s);
  }

  if (byeK > 0.02f && !dgInRift() && dgAct != DA_SPLIT) {      // 準備離開的光
    glowBegin((int)gX[0].f(), (int)gY[0].f());
    for (int i = 0; i < N; i += 2) { const int r = (int)(br[i].f() + (i < 6 ? 5.0f : 3.0f)) - 1, x = (int)bx[i].f(), y = (int)by[i].f(), a = r * 3 / 8, b = r * 3 / 4; glowAdd(x - r, y - a, r * 2 + 1, a * 2 + 1); glowAdd(x - a, y - r, a * 2 + 1, r * 2 + 1); glowAdd(x - b, y - b, b * 2 + 1, b * 2 + 1); }
    glowDraw(byeK);
  }
  {
    q16 tx = bx[DG_SEAT - 4] - bx[DG_SEAT + 4], ty = by[DG_SEAT - 4] - by[DG_SEAT + 4];
    if (tx < 0.0f) { tx = -tx; ty = -ty; }
    dgSeatA = atan2f(ty.f(), tx.f() + 0.001f);                    // 這一節龍身的斜度
    dgSeatX = (bx[DG_SEAT] + fastSin(q16(crabTilt)) * br[DG_SEAT] * 0.6f).f();
    dgSeatY = (by[DG_SEAT] - fastCos(q16(crabTilt)) * br[DG_SEAT] * 0.6f).f();
  }

  // 星空龍的全息呼吸光：像呼吸燈一樣，從龍頭慢慢流到龍尾，鱗片漸漸亮成線框、再漸漸變回來；螢光青、紫紅輪流
  const float holoB = -16.0f + fmodf(t, HOLO_EVERY) * 28.0f;
  const float gulpB = dgHolding() ? (dgEatT - EAT_T) * 80.0f - 16.0f : -99.0f;      // 吃下黑洞後，光從頭一路流到尾巴
  const bool holo = !dead && dgVar(f.variant) == 4 && !dgInRift() && dgAct != DA_SPLIT && (holoB < N + 10.0f + HOLO_W || gulpB > -16.0f), holoPink = ((int)(t / HOLO_EVERY)) & 1;
  const uint16_t hS = holoPink ? canvas.color565(255, 200, 246) : canvas.color565(196, 255, 246), hF = holoPink ? canvas.color565(255, 40, 214) : canvas.color565(0, 255, 214), hD = holoPink ? canvas.color565(150, 30, 142) : canvas.color565(20, 146, 140), hK = holoPink ? canvas.color565(34, 5, 44) : canvas.color565(3, 30, 42);
  static uint8_t litAt[DG_N + 16];                        // 每一節的亮度一張畫面只算一次
  auto litOne = [&](int i, float from) { const float d = (from - i) / HOLO_W; if (d <= 0.0f || d >= 1.0f) return 0; const float e = fastSin(d * 3.1415927f); return (int)(e * 16.0f + 0.5f); };      // 0~16，慢慢亮、慢慢暗
  if (holo) for (int i = 0; i < N + 16; i++) litAt[i] = (uint8_t)max(litOne(i - 8, holoB), litOne(i - 8, gulpB));
  auto lit = [&](int i) { return holo ? (int)litAt[i + 8] : 0; };
  auto neon = [&](uint16_t base, int e) { return e <= 0 ? base : mixCol(base, mixCol(hS, hF, e * 3 / 2 - 6), min(16, 2 + e)); };      // 淺 → 深 → 淺：兩頭是淺色、中間最飽和
  // 沿任意切線方向繪製飄帶（龍鬚、鬃毛、尾鰭皆順著身體彎曲方向飄動）
  const q16 t70 = qAng(t * 7.0f), t26 = qAng(t * 2.6f), t24 = qAng(t * 2.4f);
  auto dirRibbon = [&](q16 x, q16 y, q16 ux, q16 uy, q16 len, q16 spread, q16 ph, uint16_t c1, uint16_t c2, int thick) {
    q16 nx = -uy, ny = ux;
    q16 px = x, py = y;
    for (int k = 1; k <= 6; k++) {
      q16 u = k * q16(1.0f / 6.0f);
      q16 along = len * u * s;
      q16 side  = (spread * u + fastSin(t70 - u * 4.5f + ph) * 2.6f * u * finSway) * s;
      q16 qx = x + ux * along + nx * side;
      q16 qy = y + uy * along + ny * side;
      uint16_t col = (k <= 3) ? c1 : c2;
      cvLine((int)px, (int)py, (int)qx, (int)qy, col);
      if (thick > 1 && k <= 4) cvLine((int)px, (int)py + 1, (int)qx, (int)qy + 1, col);
      px = qx; py = qy;
    }
  };

  // 1. 尾巴火焰：一縷一縷分開，每一縷都是一條軟鏈子——根部跟著尾巴，後面的每一節慢半拍才跟上，越末端越軟
  {
    struct Strand { uint8_t node; int8_t side; q16 len, open, wid, ph; };   // 長在哪一節、哪一側、長度、張開角度、粗細、擺動先後
    static const Strand ST[5] = {
      {64, 1, 14.0f, 1.55f, 1.7f, 0.0f}, {66, -1, 14.0f, 1.45f, 1.7f, 2.1f}, {70, 1, 19.0f, 0.92f, 1.9f, 4.0f}, {70, -1, 18.0f, 0.86f, 1.9f, 1.1f}, {71, 1, 25.0f, 0.02f, 2.1f, 3.0f}
    };
    q16 kid = constrain((1.0f - s) * 2.0f, q16(0), q16(1));  // 1 = 剛孵化、0 = 長大：小龍的火焰比例上長一點、開一點、邊細一點，才看得出一縷一縷
    q16 lenK = 1.0f + 0.70f * kid, openK = 1.0f + 0.22f * kid, edge = 1.1f - 0.75f * kid;
    const int M = 9;
    const q16 gfs = gFrameScale;
    static q16 px[5][M + 1], py[5][M + 1];
    static bool  stInit = false;
    for (int k = 0; k < 5; k++) {
      const Strand &st = ST[k];
      int   a  = st.node, b = a - 5;
      q16 tx = bx[a] - bx[b], ty = by[a] - by[b], tl = qLen(tx, ty) + 0.001f;
      tx /= tl; ty /= tl;                                  // 往尾端的方向
      q16 rx = bx[a] - ty * st.side * br[a] * 0.5f, ry = by[a] + tx * st.side * br[a] * 0.5f, seg = st.len / M * s * lenK;
      bool  fresh = !stInit || born || fabsf(px[k][0] - rx) + fabsf(py[k][0] - ry) > 40.0f;
      px[k][0] = rx; py[k][0] = ry;
      for (int j = 1; j <= M; j++) {
        q16 q  = j * q16(1.0f / M);
        q16 an = st.side * st.open * openK * (1.0f - q * 0.85f) + fastSin(t26 - q * 3.4f + st.ph) * (0.10f + 0.42f * q) * finSway;   // 先往外張、再彎回後方，波浪往末端傳
        q16 ca = fastCos(an), sa = fastSin(an);
        q16 gx = px[k][j - 1] + (tx * ca - ty * sa) * seg, gy = py[k][j - 1] + (tx * sa + ty * ca) * seg;
        q16 follow = fresh ? q16(1) : min(q16(1), (0.60f - 0.38f * q) * gfs);
        px[k][j] += (gx - px[k][j]) * follow;
        py[k][j] += (gy - py[k][j]) * follow;
        q16 dx = px[k][j] - px[k][j - 1], dy = py[k][j] - py[k][j - 1], dl = qLen(dx, dy) + 0.001f;
        dl = seg / dl;                                     // 長度不變，只會彎、不會拉長
        px[k][j] = px[k][j - 1] + dx * dl;
        py[k][j] = py[k][j - 1] + dy * dl;
      }
    }
    stInit = true;
    uint16_t cFO = (uint16_t)(((cR & 0xF7DE) >> 1) + ((cOut & 0xF7DE) >> 1));   // 火焰的深色邊
    const uint16_t cFt = rim(cF, N - 1); if (vo) cFO = toV(cFO, 96, 12, 84, vk[N - 1]);
    const int tw = lit(N + 6); const uint16_t tF = mixCol(cFt, hK, tw), tH = neon(cH, tw), tL = mixCol(cFt, hD, tw); cFO = neon(cFO, tw);
    static q16 widAt[M * 2 + 1];
    if (widAt[0] == 0.0f) for (int n = 0; n <= M * 2; n++) { q16 q = q16(n) / (M * 2); widAt[n] = (1.0f - q) * (0.75f + q) * 1.15f; }
    for (int k = 0; k < 5; k++) {                          // 一縷一縷畫完，前後疊在一起時還是分得開
      int ix[M * 2 + 1], iy[M * 2 + 1], ro[M * 2 + 1], ri[M * 2 + 1];
      q16 wk = ST[k].wid * s, inner = 0.2f - 0.2f * kid;
      for (int n = 0; n <= M * 2; n++) {                   // 位置只算一次，三輪共用
        int   j = n / 2;
        q16 r = wk * widAt[n];
        ix[n] = iround((n & 1) ? (px[k][j] + px[k][j + 1]) * 0.5f : px[k][j]);
        iy[n] = iround((n & 1) ? (py[k][j] + py[k][j + 1]) * 0.5f : py[k][j]);
        ro[n] = (int)(r + edge); ri[n] = (int)(r + inner);
      }
      for (int n = 0; n <= M * 2; n++) cvFillCircle(ix[n], iy[n], ro[n], cFO);
      for (int n = 0; n <= M * 2; n++) cvFillCircle(ix[n], iy[n], ri[n], tF);
      for (int n = 0; n < M * 2; n++) if (ri[n] == 0) cvLine(ix[n], iy[n], ix[n + 1], iy[n + 1], tL);   // 細的地方連成線，尖端才不會斷成一點一點
      for (int n = 0; n < 13; n++) cvPixel(ix[n], iy[n], tH);
    }
  }
  // 2. 背鰭（依每一節局部朝向自動翻轉）
  for (int i = 3; i < N - 5; i += 5) {
    int lDir = (bx[i - 2] >= bx[i + 2]) ? 1 : -1;
    int x = (int)bx[i], y = (int)(by[i] - br[i]);
    int sway = iround(fastSin(t24 - i * q16(0.16f)) * 1.5f * s);                    // 鰭尖一片接一片地飄
    canvas.fillTriangle(x + lDir * 2, y + 1, x - lDir * 2, y + 1, x - lDir * 4 + sway, y - (int)(br[i] * 0.9f + 1), neon(rim(cF, i + 8), lit(i)));
  }

  // 3. 龍身外框與主色
  for (int i = N - 1; i >= 0; i--) cvFillCircle((int)bx[i], (int)by[i], (int)(br[i] + 1.5f), neon(rim(cOut, i), lit(i)));
  for (int i = N - 1; i >= 0; i--) cvFillCircle((int)bx[i], (int)by[i], (int)(br[i] + 0.5f), mixCol(vo ? mixCol(cY, mixCol(voidRim(i + rimT + 10), vBody, 9), vk[i]) : cY, hK, lit(i)));
  if (vo) for (int i = N - 1; i >= 0; i--) if (vk[i] >= 8 && lit(i) < 5) cvFillCircle((int)bx[i], (int)by[i], (int)(br[i] - 0.9f), vBody);      // 光環由外到內越來越暗，中間是全黑的宇宙

  // 4. 寶石反光：切面＋兩道掃過全身的亮帶＋星芒
  int shine = (int)(t * 46.0f) % 40;
  for (int i = N - 1; i >= 0; i--) {
    int x = (int)bx[i], y = (int)by[i], r = (int)(br[i] + 0.5f);
    const int e = lit(i);
    if (e >= 5) {                                           // 線框：一圈圈肋骨、交叉的斜線、中間一排數據點
      const uint16_t in = mixCol(cY, hK, e), lD = mixCol(in, hD, e), lN = neon(in, e);
      if (r < 2) { if (i & 1) cvPixel(x, y, lN); continue; }
      if (i % 4 == 0 && i >= 4) {
        const int a = i, b = i - 4; auto edge = [&](int n, int sd, int &ex, int &ey) { const int p = max(0, n - 2), q = min(N - 1, n + 2); const q16 dx = bx[p] - bx[q], dy = by[p] - by[q], l = qLen(dx, dy) + 0.001f; ex = (int)(bx[n] - dy / l * br[n] * sd); ey = (int)(by[n] + dx / l * br[n] * sd); };
        int x0, y0, x1, y1, x2, y2, x3, y3; edge(a, 1, x0, y0); edge(a, -1, x1, y1); edge(b, 1, x2, y2); edge(b, -1, x3, y3);
        cvLine(x0, y0, x3, y3, lD); cvLine(x1, y1, x2, y2, lD); cvLine(x0, y0, x1, y1, lN);
      } else if (i % 4 == 2) cvPixel(x, y, mixCol(in, cW, e));
      continue;
    }
    if (r < 2) continue;
    if (vo && vk[i] >= 8) {                                 // 身體裡的宇宙：一團團星雲，星星往尾巴流
      const int j = (i + 720 - (int)(fmodf(t, 72.0f) * 10.0f)) % 72, w = 2 * r - 1, dy = (j * 11) % w - r + 1;
      if (j % 12 < 5) cvFillRect(x - 1, y + (j % 24 < 12 ? -1 : 0), 2, 2, j % 24 < 12 ? canvas.color565(74, 24, 130) : canvas.color565(20, 58, 120));
      if (j % 3 == 0) cvPixel(x, y + dy, j % 9 == 0 ? cW : j % 9 == 3 ? canvas.color565(255, 190, 110) : canvas.color565(150, 130, 230));
      continue;
    }
    cvFillRect(x - 1, y + r - 1, 2, 2, cB);
    cvPixel(x, y - r + 1, cL);
    if (i % 6 == 0) {
      canvas.fillTriangle(x - 2, y, x, y - r + 1, x + 2, y, cL);
      canvas.fillTriangle(x - 2, y, x, y + r - 2, x + 2, y, cO);
    }
    int d = (i + 40 - shine) % 40;
    if (d < 4) cvVLine(x, y - r + 1, r + 1, (d == 1 || d == 2) ? cW : cL);
  }
  for (int k = 0; k < 3; k++) {
    q16 tw = fastSin(t * 5.0f + k * 2.1f);
    int i = 8 + k * 19;
    if (tw > 0.35f && !dead) drawDiamondStar((int)bx[i], (int)(by[i] - br[i] * 0.4f), (tw > 0.8f) ? 4 : 2, cW, cL);
  }

  // 5. 龍爪（依各自所在節段方向擺動）
  for (int i = 17; i <= 47; i += 30) {
    if (i == 17 && dgHolding() && dgEatT > 0.1f && dgEatT < EAT_T + 0.35f) continue;      // 前爪正抱著黑洞
    int lDir = (bx[i - 2] >= bx[i + 2]) ? 1 : -1;
    int x = (int)bx[i], y = (int)(by[i] + br[i]);
    const int cw = lit(i); const int cv = vo ? vk[i] : 0; const uint16_t sY = toV(c(2), 255, 176, 70, cv), sO = toV(c(1), 190, 40, 120, cv), sH = c(7), cY = neon(sY, cw), cO = mixCol(sO, hD, cw), cH = neon(sH, cw);
    int kx = x - lDir * 3, ky = y + (int)(4 * s);
    int fx = x + lDir * (int)(3 + fastSin(w + i) * 2.0f), fy = y + (int)(7 * s);
    cvLine(x, y - 1, kx, ky, cY);  cvLine(x + 1, y - 1, kx + 1, ky, cO);
    cvLine(kx, ky, fx, fy, cY);    cvLine(kx, ky + 1, fx, fy + 1, cO);
    for (int k = -1; k <= 1; k++) cvLine(fx, fy, fx + lDir * 4, fy + k * 3, cH);
  }

  if (dgIn > 5.0f) return;                                // 頭已經在裂縫裡了
  // 6. 龍頭（永遠順著頸部真實切線平滑轉向，頭頂不倒置）
  q16 ang = atan2f((by[0] - by[4]).f(), (bx[0] - bx[4]).f());
  q16 ca = fastCos(ang), sa = fastSin(ang);
  q16 hx = bx[0] + ca * 8.0f * s, hy = by[0] + sa * 8.0f * s;
  static q16 dgRollGoal = 1.0f;
  if (fabsf(ca) > 0.15f && !(acting && (dgAct == DA_LOOP || dgAct == DA_COIL))) dgRollGoal = (ca < 0.0f) ? -1.0f : 1.0f;                       // 剛好朝正上／正下時先維持原樣，不來回翻
  dgRoll += (dgRollGoal - dgRoll) * min(1.0f, 0.22f * gFrameScale);                     // 頭慢慢翻正，不會瞬間上下顛倒
  dgFaceA = ang.f();
  dgMouthX = (hx + ca * 10.0f * s - sa * 3.0f * s * dgRoll).f();
  dgMouthY = (hy + sa * 10.0f * s + ca * 3.0f * s * dgRoll).f();
  q16 flipY = (fabsf(dgRoll) < 0.6f) ? q16((dgRoll < 0.0f) ? -0.6f : 0.6f) : dgRoll;           // 鬃毛和龍鬚用

  // 頸後鬃毛
  for (int k = 0; k < 4; k++)
    dirRibbon(bx[0] - ca * 2.0f * s, by[0] - sa * 2.0f * s, -ca, -sa, 16.0f - k * 1.5f, (-4.5f + k * 3.0f) * flipY, k * 1.1f, neon(toV(cF, 255, 170, 60, hv), lit(-2)), mixCol(toV(cR, 255, 50, 150, hv), hD, lit(-2)), 2);

  const uint16_t vY = toV(cY, 62, 22, 104, hv), vL = toV(cL, 255, 160, 50, hv), vO = toV(cO, 14, 5, 32, hv), vR = toV(cR, 255, 60, 130, hv), vU = toV(cB, 110, 44, 180, hv);
  auto headColor = [&](char ch) {
    return (ch == 'y') ? vY : (ch == 'L') ? vL : (ch == 'o') ? vO : (ch == 'h') ? cH :
           (ch == 'r') ? vR : (ch == 'w') ? (deadK > 0.5f ? vO : cW) : (ch == 'b') ? vU : cOut;
  };
  // 每一欄沿著頭的方向走多少，先算好（1/256 像素），裡面只剩整數加法
  int colDX[26], colDY[26];
  for (int col = 0; col < 26; col++) {
    q16 lx = (col - 12.5f) * s;
    colDX[col] = (hx + lx * ca).v >> 8;
    colDY[col] = (hy + lx * sa).v >> 8;
  }
  bool  stacked = fabsf(dgRoll) < 0.97f;                      // 平常側面朝我們：只畫一層；翻頭時才整疊一起轉
  q16 rollA   = (1.0f - dgRoll) * 1.5707963f;               // 0 = 朝右的側臉，90 度 = 頭頂朝我們，180 度 = 朝左的側臉
  q16 cr = stacked ? fastCos(rollA) : q16((dgRoll < 0.0f) ? -1.0f : 1.0f), sr = stacked ? fastSin(rollA) : q16(0);
  int   zMax = stacked ? 7 : 0, zDir = (cr >= 0.0f) ? 1 : -1;
  static uint8_t headLo[17][26], headHi[17][26];             // 每一格在哪幾層看得到，只在第一次算
  static bool    headInit = false;
  if (!headInit) {
    headInit = true;
    for (int row = 0; row < 17; row++)
      for (int col = 0; col < 26; col++) {
        int lo = 99, hi = 0;
        if (DRAGON_HEAD[row][col] != '.') dragonHeadDepth(row, col, DRAGON_HEAD[row][col], lo, hi);
        headLo[row][col] = lo; headHi[row][col] = hi;
      }
  }
  {                                                         // 吐息、射擊、吃黑洞時張開嘴
    const float bt = breathClock(); const bool wide = (dgAct == DA_GATE && (gateHelp > 0.0f || (gateOrb == 1 && gateOrbT < 0.4f))) || (bt > -0.18f && bt < (dgAct == DA_GALAXY ? GAL_STOP : 2.1f) + 0.12f && dgAct != DA_NONE && (dgAct != DA_GALAXY || galMode == 3)) || (dgAct == DA_GALAXY && galMode == 2) || (dgHolding() && dgEatT > 2.2f && dgEatT < EAT_T + 0.1f);
    dgJaw += ((wide ? 1.0f : 0.0f) - dgJaw) * min(1.0f, 0.30f * gFrameScale);
  }
  int jawX[26] = {}, jawY[26] = {};                         // 下巴以臉頰為軸往下轉，越前面張越開
  const bool jaw = dgJaw > 0.06f;
  if (jaw) for (int col = 8; col < 26; col++) { const q16 e = q16(dgJaw * (col - 7) * 0.46f) * cr * s; jawX[col] = (-e * sa).v >> 8; jawY[col] = (e * ca).v >> 8; }
  const int hw = lit(-8); const uint16_t hOut = neon(vo ? mixCol(cOut, voidRim(rimT - 8), hv) : cOut, hw);
  int32_t rowOx[17], rowOy[17];                               // 1/65536 像素
  q16   sa16 = sa * s, ca16 = ca * s;
  int32_t zOx = (-sr * sa16).v, zOy = (sr * ca16).v;
  for (int row = 0; row < 17; row++) { q16 l = (row - 8.5f) * cr; rowOx[row] = (-l * sa16).v; rowOy[row] = (l * ca16).v; }
  for (int pass = 0; pass < 2; pass++) {
    if (pass && jaw) for (int col = 9; col < 20; col++) {   // 嘴裡面
      const int ax = (colDX[col] + (rowOx[13] >> 8)) >> 8, ay = (colDY[col] + (rowOy[13] >> 8)) >> 8, bx1 = (colDX[col] + (rowOx[14] >> 8) + jawX[col]) >> 8, by1 = (colDY[col] + (rowOy[14] >> 8) + jawY[col]) >> 8;
      const uint16_t in = canvas.color565(132, 14, 58); cvLine(ax, ay, bx1, by1, in); cvLine(ax + 1, ay, bx1 + 1, by1, in);
    }
    for (int row = 16; row >= 0; row--) {                     // 由遠到近：先下巴後頭頂，先遠的那一側再近的那一側
      for (int zi = -zMax; zi <= zMax; zi++) {
        int   z  = zi * zDir, az = abs(z);
        int   ox = (rowOx[row] + z * zOx) >> 8, oy = (rowOy[row] + z * zOy) >> 8;
        for (int col = 0; col < 26; col++) {
          char ch = DRAGON_HEAD[row][col];
          if (ch == '.') continue;
          if (stacked) {
            int lo = headLo[row][col], hi = headHi[row][col];
            if (az < lo || az > hi) continue;
            if (az < hi && row < 11 && ch != 'h' && ch != 'o') ch = (az == 0) ? 'L' : 'y';   // 眼睛、眉毛只在最外面那層；頭頂正中間一條亮脊
          }
          int x0 = (colDX[col] + ox + (row >= 14 ? jawX[col] : 0)) >> 8, y0 = (colDY[col] + oy + (row >= 14 ? jawY[col] : 0)) >> 8;
          if (pass == 0) cvFillRect(x0 - 1, y0 - 1, 3, 3, hOut);
          else if (hw) cvFillRect(x0, y0, 2, 1, mixCol(headColor(ch), ch == 'w' ? cW : ch == 'h' ? hF : (row + col) % 4 == 0 || (row - col + 40) % 4 == 0 ? hD : hK, hw));
          else if (ch == 'h' && stacked && zi < 0) cvFillRect(x0, y0, 2, 1, cO);              // 比較遠的那支角暗一點，兩支才分得開
          else           cvFillRect(x0, y0, 2, (stacked && ch != 'h') ? 2 : 1, headColor(ch));
        }
      }
    }
  }
  // 龍鬚（順著龍頭切線往後飄）
  if (coil < 0.25f) {
    dirRibbon(hx + ca * 9.0f * s, hy + sa * 9.0f * s, -ca, -sa, 23.0f, -11.0f * flipY, 0.0f, toV(cL, 255, 170, 60, hv), cH, 1);
    dirRibbon(hx + ca * 9.0f * s, hy + sa * 9.0f * s, -ca, -sa, 21.0f,  11.0f * flipY, 2.0f, toV(cL, 255, 170, 60, hv), cH, 1);
  }
  if (holo) {                                             // 淡淡的光暈跟著最亮的地方走，一樣慢慢亮、慢慢暗
    const float at = (gulpB > -16.0f ? gulpB : holoB) - HOLO_W * 0.5f; const int n = constrain((int)at, 0, N - 1); const float off = min(1.0f, fabsf(at - n) / 20.0f);
    glowDisc((int)bx[n], (int)by[n], (int)(18 * s), holoPink ? RGB{255, 60, 220} : RGB{40, 255, 220}, 0.34f * (1.0f - off));
  }
}

// 多段鋸齒閃電繪製（含外層電暈＋純白電核＋隨機小分支）
void drawLightningBolt(int x0, int y0, int x1, int y1, int segs, int jitter, uint16_t glowCol, uint16_t coreCol) {
  int px = x0, py = y0;
  for (int i = 1; i <= segs; i++) {
    float u = (float)i / (float)segs;
    int nx = x0 + (int)((x1 - x0) * u);
    int ny = y0 + (int)((y1 - y0) * u);
    if (i < segs) {
      nx += random(-jitter, jitter + 1);
      ny += random(-jitter, jitter + 1);
    }
    canvas.drawLine(px, py, nx, ny, glowCol);
    canvas.drawLine(px, py + 1, nx, ny + 1, glowCol);
    canvas.drawLine(px, py, nx, ny, coreCol);
    // 偶爾分出一條細小電弧分支
    if (i == segs / 2 && random(0, 3) == 0) {
      int bx = nx + random(-jitter * 2, jitter * 2 + 1);
      int by = ny + random(-jitter * 2, jitter * 2 + 1);
      canvas.drawLine(nx, ny, bx, by, glowCol);
    }
    px = nx; py = ny;
  }
}

// ================= 星空龍的裂縫、銀河、流星 =================
static inline uint16_t starCol(int r, int g, int b, float m) { int k = (int)(m * 256.0f); k = k < 0 ? 0 : k > 256 ? 256 : k; return (uint16_t)(((r * k >> 11) << 11) | ((g * k >> 10) << 5) | (b * k >> 11)); }
static uint8_t riftArc[65];                               // 圓弧的高度表，不用每一行都開根號
static const RGB STAR_HUE[3] = {{255, 110, 210}, {110, 220, 255}, {206, 150, 255}};
static int16_t riftL[SCREEN_H], riftR[SCREEN_H];
// 一個兩條旋臂的小銀河；inRift = 只畫在裂縫裡面，否則只補在空的地方
static void drawGalaxy(float cx, float cy, float R, float sq, float t, float A, bool inRift) {
  if (A < 0.04f || R < 3.0f) return;
  if (inRift) for (int k = 13; k >= 0; k--) {             // 旋臂的雲氣
    const float q = (k + 2) / 16.0f, a = (k & 1 ? 3.1416f : 0.0f) + q * 5.6f - t * 1.5f, r = R * q; const int x = (int)(cx + fastCos(a) * r), y = (int)(cy + fastSin(a) * r * sq), z = max(2, (int)(R * (0.20f - 0.07f * q))); const RGB &h = STAR_HUE[k % 3]; const uint16_t cc = starCol(26 + h.r * 0.36f, 12 + h.g * 0.26f, 66 + h.b * 0.36f, 1 - q * 0.45f);
    for (int j = -z; j <= z; j++) { const int yy = y + j, w = z * riftArc[min(64, abs(j) * 64 / z)] / 255; if (yy < 0 || yy >= SCREEN_H) continue; const int xa = max(x - w, riftL[yy] + 1), xb = min(x + w, riftR[yy] - 1); if (xb >= xa) cvFillRect(xa, yy, xb - xa + 1, 1, cc); }
  }
  for (int k = 0; k < 84; k++) {
    const float q = (k + 1) / 84.0f, a = (k & 1 ? 3.1416f : 0.0f) + q * 5.6f - t * 1.5f + (k * 37 % 11 - 5) * 0.045f, r = R * q, m = A * (1.0f - q * 0.62f) * (0.72f + 0.28f * fastSin(t * 5 + k * 1.7f));
    const int x = (int)(cx + fastCos(a) * r), y = (int)(cy + fastSin(a) * r * sq), z = k % 3 ? 2 : 1; const RGB &h = STAR_HUE[k % 3]; const uint16_t c = k % 7 == 0 ? starCol(255, 250, 255, m) : starCol(h.r, h.g, h.b, m);
    if (!inRift) backBox(x, y, z, z, c); else if (y >= 0 && y < SCREEN_H && x > riftL[y] + 1 && x + z < riftR[y]) cvFillRect(x, y, z, z, c);
  }
  if (!inRift) { glowDisc((int)cx, (int)cy, (int)(R * 0.45f), {190, 130, 255}, 0.55f * A); return; }
  cvFillCircle((int)cx, (int)cy, max(2, (int)(R * 0.13f)), starCol(214, 160, 255, A)); cvFillCircle((int)cx, (int)cy, max(1, (int)(R * 0.07f)), starCol(255, 250, 255, A));
}
// 宇宙裂縫：斜斜的一道口子，裡面是深色的宇宙、星星和銀河，邊緣發光
static void drawRift(const Rift &r, float t) {
  if (r.open < 0.03f) return;
  const bool torn = &r == &dgRift[0] && dgCut < 8.0f; const float seen = torn ? constrain((dgCut + 1.0f) * 0.5f, 0.0f, 1.0f) : 1.0f, lit = r.open * seen;
  const float H = torn ? r.h : r.h * min(1.0f, r.open * 2.0f), W = r.w * r.open * (((gagS[0].i >= 0 && gagS[0].p == 3) || (gagS[1].i >= 0 && gagS[1].p == 3)) && &r == &dgRift[0] ? 1.0f + 0.16f * fastSin(t * 34.0f) : 1.0f); const int h = (int)H; if (h < 2) return;
  for (int k = 0; k < 14; k++) {                          // 周圍的星塵被吸進去
    const float q = fmodf(t * 0.8f + k * 0.0714f, 1.0f), d = W + 62.0f * (1.0f - q), a = k * 2.4f, m = lit * min(1.0f, q * 3) * 0.9f; const RGB &c = STAR_HUE[k % 3];
    const float ca = fastCos(a), sa = fastSin(a) * 0.8f; float x = r.x + ca * d, y = r.y + sa * d;
    for (int j = 0; j < 5; j++) { backBox((int)x, (int)y, j ? 1 : 2, j ? 1 : 2, starCol(c.r, c.g, c.b, m * (1 - j * 0.18f))); x += ca * 2; y += sa * 2; }
  }
  for (auto &v : riftL) v = 999; for (auto &v : riftR) v = -1;
  if (!riftArc[0]) for (int i = 0; i <= 64; i++) riftArc[i] = (uint8_t)(255 * sqrtf(1.0f - i * i / 4096.0f));
  int pl = 0, pr = 0, py = 0; const float iH = 1.0f / H; const uint16_t wl = starCol(142, 72, 216, 1), wd = starCol(70, 28, 132, 1);
  for (int i = -h; i <= h; i++) {                         // 洞口和洞壁的厚度：左邊受光、右邊背光
    const float v = i * iH; const int y = (int)r.y + i; if (y < VIEW_Y0 || y > VIEW_Y1) continue;
    const float g = torn ? constrain((dgCut - v) / 0.8f, 0.0f, 1.0f) : 1.0f; if (g <= 0.0f) break;                 // 爪子還沒劃到的地方還沒裂開
    const float w = W * (g < 1.0f ? dgEase(g) : 1.0f) * riftArc[min(64, (int)(fabsf(v) * 64.0f))] * (1.0f / 255.0f) * (0.90f + 0.08f * fastSin(i * 0.31f + 1.0f) + 0.05f * fastSin(i * 0.53f + t * 3)), c = r.x - i * 0.26f; const int a = (int)(c - w), b = (int)(c + w), m = (a + b) / 2;
    riftL[y] = a; riftR[y] = b; if (b <= a) continue;
    cvFillRect(a, y, m - a + 1, 1, wl); cvFillRect(m, y, b - m + 1, 1, wd);
  }
  if (W > 5.0f) {
    const float fr = fmodf(t * 0.8f, 1.0f), sway = 3.0f * fastSin(t * 0.9f);
    const int cx8 = (int)(r.x * 256.0f), iy = (int)r.y;
    for (int j = 0; j < 6; j++) {                         // 一圈一圈往深處退的洞壁，越裡面越小越暗，左右縮得比上下快
      const float z = j ? (j - 1 + fr) * 0.38f + 0.20f : 0.20f, k = 1.0f / (1.0f + z * 1.25f), ky = 0.25f + 0.75f * k, dim = k * k; const int hh = (int)(h * ky), k8 = (int)(k * 256), inv = (int)(256.0f / ky), sw8 = cx8 + (int)(sway * (1.0f - k) * 256);
      const uint16_t in = starCol(8 + 74 * dim, 5 + 26 * dim, 30 + 112 * dim, 1), hi = starCol(26 + 214 * dim, 14 + 128 * dim, 60 + 195 * dim, 1), lo = starCol(12 + 92 * dim, 8 + 44 * dim, 40 + 140 * dim, 1);
      for (int i = -hh; i <= hh; i++) {
        const int y = iy + i, o8 = i * inv, y0 = iy + o8 / 256; if (y < VIEW_Y0 || y > VIEW_Y1 || y0 < 0 || y0 >= SCREEN_H || riftR[y0] <= riftL[y0] || riftR[y] <= riftL[y]) continue;
        const int c = sw8 - i * 67, c0 = cx8 - (o8 * 67 >> 8), a = max((c + ((riftL[y0] * 256 - c0) * k8 >> 8)) >> 8, riftL[y] + 1), b = min((c + ((riftR[y0] * 256 - c0) * k8 >> 8)) >> 8, riftR[y] - 1); if (b <= a) continue;
        cvFillRect(a, y, b - a + 1, 1, in); if (j) { cvPixel(a, y, hi); cvPixel(b, y, lo); }
      }
    }
    for (int k = 0; k < 30; k++) {                        // 星星由洞口往深處飛，近的大、遠的小
      const float q = fmodf(t * 0.45f + k * 0.0618f * 5, 1.0f), d = 1.0f / (1.0f + q * 3.0f), a = k * 2.4f, rr = 0.55f + 0.4f * (k % 5) * 0.25f, ey = fastSin(a) * H * rr * (0.25f + 0.75f * d); const int y = (int)(r.y + ey), x = (int)(r.x - ey * 0.26f + fastCos(a) * W * rr * d * 1.1f + sway * (1 - d)), z = d > 0.62f ? 2 : 1;
      if (y < 0 || y >= SCREEN_H || x <= riftL[y] + 1 || x + z >= riftR[y]) continue; cvFillRect(x, y, z, z, starCol(235, 226, 255, min(1.0f, q * 6) * (0.35f + 0.65f * d)));
    }
    drawGalaxy(r.x + sway * 0.7f, r.y, min(W * 1.0f, H * 0.52f), 0.90f, t, torn ? r.open * constrain(dgCut, 0.0f, 1.0f) : r.open, true);
  }
  const uint16_t e1 = starCol(196, 104, 255, 1), e2 = starCol(255, 232, 255, 1), e3 = starCol(120, 50, 210, 1), e4 = starCol(224, 150, 255, 1);
  for (int i = -h; i <= h; i++) {                         // 發光的邊：左邊亮、右邊暗一點
    const int y = (int)r.y + i; if (y < VIEW_Y0 || y > VIEW_Y1 || riftR[y] < 0) continue; const int a = riftL[y], b = riftR[y];
    if (py) { const int l0 = min(pl, a), l1 = max(pl, a), r0 = min(pr, b), r1 = max(pr, b); cvPixel(l0 - 1, y, e1); cvFillRect(l0, y, l1 - l0 + 1, 1, e2); cvFillRect(r0, y, r1 - r0 + 1, 1, e4); cvPixel(r1 + 1, y, e3); }
    pl = a; pr = b; py = y;
  }
  if (lit > 0.3f) for (int k = 0; k < 9; k++) {           // 撕開時掀起來的碎片，浮在洞口外面
    const float v = (k * 0.618f - (int)(k * 0.618f)) * 1.7f - 0.85f, sd = k & 1 ? 1.0f : -1.0f, u = fastSin(t * 1.6f + k * 1.9f); const int y = (int)(r.y + v * H + u * 2); if (y < VIEW_Y0 + 4 || y > VIEW_Y1 - 4 || riftR[y] < 0) continue;
    const int x = (int)((sd > 0 ? riftR[y] : riftL[y]) + sd * (6.0f + (k % 3) * 3.0f + u * 1.5f)), z = (int)((3 + k % 3) * lit); canvas.fillTriangle(x - z, y + z, x, y - z, x + z, y + 1, starCol(112, 54, 196, 1)); canvas.fillTriangle(x - z, y + z, x, y - z, x, y + 1, starCol(226, 168, 255, 1));
  }
  glowDisc((int)r.x, (int)r.y, (int)(H * 1.05f), {130, 60, 230}, 0.42f * lit);
}
// 穿過去的地方：中線亮一道光，往外盪開一圈圈波紋（畫在龍和魚的前面）
static void drawRiftSeam(const Rift &r, float t) {
  for (int k = 0; k < 2; k++) {
    const float q = fmodf(t * 1.5f + k * 0.5f, 1.0f), rx = 3 + 11 * q, ry = 9 + 15 * q; const uint16_t c = starCol(214, 150, 255, (1 - q) * r.open);
    for (int j = 0; j < 30; j++) { const float a = j * 0.2094f, yy = fastSin(a) * ry; const int x = (int)(r.x - yy * 0.26f + fastCos(a) * rx), y = (int)(r.y + yy); if (y >= 0 && y < SCREEN_H && x > riftL[y] && x < riftR[y] && dgPast(x, y)) cvPixel(x, y, c); }
  }
  for (int i = -11; i <= 11; i++) { const float m = (1.0f - i * i / 132.0f) * (0.8f + 0.2f * fastSin(t * 20 + i)) * r.open; const int x = (int)(r.x - i * 0.26f), y = (int)r.y + i; cvFillRect(x - 1, y, 3, 1, starCol(188, 104, 255, m)); if (abs(i) < 9) cvPixel(x, y, starCol(255, 240, 255, m)); }
}
static void drawRiftSeam(float t) {                       // 龍的身體正好壓在中線上才亮
  if (dgSeamK < 0) return;
  bool in = false, out = false; for (int i = 0; i < DG_N; i += 2) (dgPast(dgX[i], dgY[i]) ? in : out) = true;
  if (in && out) drawRiftSeam(dgRift[dgSeamK], t);
}
// 龍爪往前一揮，前面的水被撕出三道光痕
static void drawStarClaw(const Rift &r, float p, float t) {
  if (p <= 0.502f || p > 0.68f) return;
  const float H = r.h, S = dgStarSide;
  if (dgCut < 8.0f) for (int i = -(int)H; i <= (int)H; i++) {      // 爪子揮到哪就劃到哪：三道爪痕往上收成一道，後面跟著裂開
    const float v = i / H, a = (dgCut - v) / 0.8f; if (a < 0.0f) break; if (a >= 1.0f) continue;
    const float e = 1.0f - v * v, c = 1.0f - dgEase(a); const int z = (int)((1.2f + 3.0f * e) * c + 0.3f); if (z < 1) continue;
    for (int pass = 0; pass < 2; pass++) for (int k = -1; k <= 1; k++) { if (k && a < 0.05f) continue; const int x = (int)(r.x - i * 0.26f + (k * 12.0f + S * 5 * e) * c) - z / 2; if (pass) cvFillRect(x, (int)r.y + i, z, 1, starCol(255, 232, 255, 1)); else cvFillRect(x - 1, (int)r.y + i, z + 2, 1, starCol(170, 70, 255, 1)); }
  }
  // 龍自己的前爪：抬起來往前一揮，爪尖帶著一小段光
  const float A = 1.0f - dgEase((p - 0.60f) / 0.03f); if (A < 0.05f) return;
  const float up = dgEase((p - 0.502f) / 0.022f), sw = dgEase((p - 0.528f) / 0.052f), k = min(up, A), th = 0.9f - 2.0f * k + 2.1f * sw * k; const RGB *P = DRAGON_PAL[4];
  const float sx = dgX[9], sy = dgY[9] + 2, ex = sx + S * fastCos(th * 0.6f) * 7, ey = sy + fastSin(th * 0.6f) * 7, hx = ex + S * fastCos(th) * 8, hy = ey + fastSin(th) * 8;
  if (sw > 0.05f && sw < 0.98f) for (int j = 0; j < 12; j++) { const float a = th - j * 0.11f; if (a < -1.15f) break; for (int n = 0; n < 3; n++) cvFillRect((int)(ex + S * fastCos(a) * (13 + n * 3)), (int)(ey + fastSin(a) * (13 + n * 3)), 2, 2, starCol(255, 190, 255, 1 - j / 12.0f)); }
  const uint16_t edge = starCol(P[0].r, P[0].g, P[0].b, 1), body = starCol(P[2].r, P[2].g, P[2].b, 1), lit = starCol(P[3].r, P[3].g, P[3].b, 1), nail = starCol(255, 244, 205, 1);
  for (int pass = 0; pass < 2; pass++) for (int j = 0; j <= 10; j++) { const float u = j / 10.0f, x = u < 0.5f ? sx + (ex - sx) * u * 2 : ex + (hx - ex) * (u * 2 - 1), y = u < 0.5f ? sy + (ey - sy) * u * 2 : ey + (hy - ey) * (u * 2 - 1); if (pass) { cvFillRect((int)x - 1, (int)y - 1, 3, 3, body); cvPixel((int)x, (int)y - 1, lit); } else cvFillRect((int)x - 2, (int)y - 2, 5, 5, edge); }
  for (int n = -1; n <= 1; n++) { const float a = th + n * 0.55f; const int x1 = (int)(hx + S * fastCos(a) * 6), y1 = (int)(hy + fastSin(a) * 6); cvLine((int)hx, (int)hy, x1, y1, nail); cvLine((int)hx, (int)hy + 1, x1, y1, nail); }
}
// 好奇的魚：湊到裂縫前面看一看，鑽進去，馬上被踢出來
static void gagStart(const Rift &R) {
  gagS[0].i = gagS[1].i = -1;
  for (int n = 0; n < 2; n++) {                           // 最近的兩條；第二條從另一邊進去，才不會撞在一起
    float best = 1e9f; int pick = -1;
    for (int i = 0; i < MAX_FISH; i++) { const Fish &f = fishes[i]; if (!f.active || f.dying || f.corpse || f.species == SP_DRAGON || iceHold[i] > 0.0f || i == gagS[0].i) continue; const float d = fabsf(f.x - R.x) + fabsf(f.y - R.y); if (d < best) { best = d; pick = i; } }
    if (pick < 0) break;
    GagState &g = gagS[n]; g = GagState{}; g.i = pick; g.p = 1; g.e = n ? -gagS[0].e : fishes[pick].x >= R.x ? 1.0f : -1.0f;
  }
}
void gagFish(Fish &f, float step) {
  const Rift &R = dgRift[0]; const float dt = step / 50.0f, E = dgGagE, wasX = f.x, wasY = f.y; dgGagT += dt; dgGagAll += dt;
  float face = -E, eff = 0.6f; f.sleeping = false; f.noSleep = max(f.noSleep, 4.0f); mating.active = false;
  if (dgGagP == 1) {                                      // 游到裂縫前面，停下來看
    const float tx = R.x + E * 40.0f, dx = tx - f.x, dy = R.y - f.y, v = 1.5f * step; f.x += constrain(dx * 0.10f * step, -v, v); f.y += constrain(dy * 0.08f * step, -v, v);
    if (fabsf(dx) > 6.0f) face = dx > 0 ? 1.0f : -1.0f; else eff = 0.3f;
    if (fabsf(dx) > 4.0f || fabsf(dy) > 5.0f || f.turnScale * -E < 0.95f) dgGagT = 0.0f;
    if (dgGagT > 0.7f && (gagN == 0 || gagS[0].i < 0 || gagS[0].p >= 3 || (gagS[0].p == 2 && gagS[0].t > 0.35f))) { dgGagP = 2; dgGagT = 0.0f; }
  } else if (dgGagP == 2) {                               // 鑽進去
    f.x -= E * (0.6f + min(1.4f, dgGagT * 3.0f)) * step; f.y += (R.y - f.y) * min(1.0f, 0.1f * step); eff = 1.0f;
    if ((f.x - R.x) * E < -34.0f) { dgGagP = 3; dgGagT = 0.0f; }
  } else if (dgGagP == 3) {                               // 在裡面一會兒
    f.x = R.x; f.y = R.y;
    if (dgGagT > 0.95f) { dgGagP = 4; dgGagT = 0.0f; dgGagY = R.y; fishSkinT[dgGag] = FSKIN_SEC; for (int k = 0; k < 10; k++) { const float a = k * 0.6283f; spawnSparkleVel(R.x + E * 12, R.y, fastCos(a) * 1.3f + E * 0.5f, fastSin(a) * 1.1f, {255, 236, 140}, 3, 22.0f, false); } }
  } else {                                                // 被踢出來：一路翻滾，停下來頭暈
    const float q = min(1.0f, dgGagT / 1.05f), o = 1.0f - q, k = 1.0f - o * o * sqrtf(o + 0.0001f), room = (E > 0 ? VIEW_X1 - R.x : R.x - VIEW_X0) - 32.0f;
    if (dgGagP == 4) { f.x = R.x + E * min(92.0f, room) * k; f.y = dgGagY - 24.0f * fastSin(k * 3.1415927f); dgGagA = E * 12.566371f * (k - 1.0f); eff = 1.0f; if (q >= 1.0f) { dgGagP = 5; dgGagT = 0.0f; dgGagA = 0.0f; } }
    else { dgGagA = 0.22f * fastSin(dgGagT * 7.0f) * max(0.0f, 1.0f - dgGagT / 1.7f); eff = 0.15f; if (dgGagT > 1.7f) dgGag = -1; }
  }
  f.vx = constrain((f.x - wasX) / max(step, 0.05f), -1.5f, 1.5f); f.vy = dgGagP >= 3 ? 0.0f : constrain((f.y - wasY) / max(step, 0.05f), -0.6f, 0.6f);
  f.turnScale += constrain(face - f.turnScale, -3.6f * dt, 3.6f * dt); f.targetVx = face * 0.6f; f.effort += (eff - f.effort) * min(1.0f, 0.12f * step); f.tailPhase += (0.10f + 0.30f * f.effort) * step;
  f.baseY = f.depthGoal = constrain(f.y, WATER_SURFACE_Y + 24.0f, (float)(VIEW_Y1 - 48));
  if (dgGagAll > 22.0f) dgGag = -1;
}
// 先把魚單獨畫好，再轉個角度貼上去；進到裂縫裡的部分不畫
void drawGagFish(int i, float t) {
  const Rift &R = dgRift[0]; const Fish &f = fishes[i]; const float E = dgGagE; if (dgGagP == 3) return;
  const bool clip = dgGagP == 2 || (dgGagP == 4 && dgGagT < 0.30f); if (!clip && fabsf(dgGagA) < 0.02f) drawTankFishOne(i, t);
  else {
    const int hw = 42, hh = 34, x0 = max(VIEW_X0, (int)f.x - hw), y0 = max(VIEW_Y0, (int)f.y - hh), w = min(VIEW_X1, (int)f.x + hw) - x0 + 1, h = min(VIEW_Y1, (int)f.y + hh) - y0 + 1; if (w <= 0 || h <= 0) return;
    RowKeep keep, art;
    if (keep.make(w, h) && art.make(w, h)) {
      for (int r = 0; r < h; r++) { uint16_t *p = canvasBuf + (y0 + r) * SCREEN_W + x0; memcpy(keep(r), p, w * 2); memset(p, 0, w * 2); }
      drawTankFishOne(i, t);
      for (int r = 0; r < h; r++) { uint16_t *p = canvasBuf + (y0 + r) * SCREEN_W + x0; memcpy(art(r), p, w * 2); memcpy(p, keep(r), w * 2); }
      const int ca = (int)(fastCos(dgGagA) * 1024), sa = (int)(fastSin(dgGagA) * 1024), cx = (int)f.x - x0, cy = (int)f.y - y0;
      for (int y = -hw; y <= hw; y++) for (int x = -hw; x <= hw; x++) {
        const int sx = cx + ((x * ca + y * sa + 512) >> 10), sy = cy + ((y * ca - x * sa + 512) >> 10); if (sx < 0 || sy < 0 || sx >= w || sy >= h) continue;
        const uint16_t c = art(sy)[sx]; if (!c) continue;
        const int px = (int)f.x + x, py = (int)f.y + y; if (px < VIEW_X0 || px > VIEW_X1 || py < VIEW_Y0 || py > VIEW_Y1) continue;
        if (clip && (px - (int)(R.x - (py - R.y) * 0.26f)) * E < 0) continue;
        canvasBuf[py * SCREEN_W + px] = c;
      }
    } else drawTankFishOne(i, t);
  }
  if (clip && fabsf(f.x - R.x) < 20.0f) { dgSeamK = 0; dgSeamS = -E; drawRiftSeam(R, t); }
  if (dgGagP == 4 && dgGagT < 0.36f) {                    // 從裂縫裡伸出來踢一腳的龍爪
    const RGB *P = DRAGON_PAL[4]; const float n = 24.0f * fastSin(dgGagT / 0.36f * 3.1415927f); const uint16_t body = starCol(P[2].r, P[2].g, P[2].b, 1), edge = starCol(P[0].r, P[0].g, P[0].b, 1), nail = starCol(255, 244, 205, 1); const int y = (int)R.y + 6, x = (int)(R.x + E * n);
    for (int pass = 0; pass < 2; pass++) for (int k = 0; k <= (int)n; k++) { const int z = 2 + 2 * k / max(1, (int)n) - pass, yy = y - (int)(3 * fastSin(k / n * 3.1415927f)); cvFillRect((int)(R.x + E * k) - 1, yy - z, 2, z * 2, pass ? body : edge); if (pass) { cvPixel((int)(R.x + E * k), yy - z, starCol(P[3].r, P[3].g, P[3].b, 1)); if (k % 5 == 2) cvVLine((int)(R.x + E * k), yy - z + 1, z, edge); } }      // 手臂從深處伸出來：裡面細、外面粗
    cvFillCircle(x, y, 5, edge); cvFillCircle(x, y, 4, body); for (int k = -1; k <= 1; k++) { cvLine(x, y + k * 3, x + (int)(E * 9), y + k * 5, nail); cvLine(x, y + k * 3 + 1, x + (int)(E * 9), y + k * 5, nail); }
  }
  if (dgGagP == 5) for (int k = 0; k < 3; k++) {          // 頭上轉圈圈的星星
    const float a = t * 5.0f + k * 2.0944f, m = min(1.0f, (1.7f - dgGagT) * 3.0f), s = getFishScale(f); const int x = (int)(f.x + (f.turnScale >= 0 ? 9 : -9) * s + fastCos(a) * 11), y = (int)(f.y - 19 * s + fastSin(a) * 3.5f); const uint16_t c = starCol(255, 226, 90, m); cvHLine(x - 1, y, 3, c); cvVLine(x, y - 1, 3, c);
  }
}
static const uint8_t DGC_LINK[12][2] = {{9, 8}, {7, 9}, {9, 10}, {10, 11}, {11, 12}, {12, 13}, {13, 7}, {2, 14}, {4, 15}, {0, 16}, {0, 17}, {0, 18}};
static void starLine(float x0, float y0, float x1, float y1, float m) {
  const float dx = x1 - x0, dy = y1 - y0; const int n = max(1, (int)max(fabsf(dx), fabsf(dy))), sx = (int)(dx * 256 / n), sy = (int)(dy * 256 / n); const uint16_t c = starCol(176, 178, 255, m), g = starCol(80, 60, 168, m); int x = (int)(x0 * 256), y = (int)(y0 * 256);
  for (int j = 0; j <= n; j++, x += sx, y += sy) { backPix(x >> 8, y >> 8, c); backPix(x >> 8, (y >> 8) + 1, g); }
}
// lit = 身體亮到第幾顆、full = 頭和爪子畫出來多少、A = 亮度、pulse = 光跑到第幾顆、fall = 散開多少、fly = 從 (fx, fy) 飛到定位多少、k = 大小
static void drawConstellation(float side, float t, float lit, float full, float A, float pulse, float fall, float fly, float fx, float fy, float k) {
  const int N = 19; float X[N], Y[N]; if (A < 0.03f) return;
  if (!riftArc[0]) for (int i = 0; i <= 64; i++) riftArc[i] = (uint8_t)(255 * sqrtf(1.0f - i * i / 4096.0f));
  for (int i = 0; i < N; i++) { dgStarPt(i, side, X[i], Y[i], k); if (fly < 1.0f) { const float e = dgEase(fly * 1.4f - i * 0.02f); X[i] = fx + (X[i] - fx) * e; Y[i] = fy + (Y[i] - fy) * e - 18.0f * fastSin(e * 3.1416f); } Y[i] += fall * fall * (16.0f + i * 7 % 23) + fastSin(t * 1.3f + X[i] * 0.05f) * 1.6f; X[i] += fall * (i * 5 % 13 - 6); }
  const float L = A * (1.0f - min(1.0f, fall * 2.0f));
  if (fly >= 1.0f && L > 0.05f) {
    for (int i = 0; i < 7; i++) { const float g = constrain(lit - 1 - i, 0.0f, 1.0f); if (g <= 0.0f) break; const float b = max(0.0f, 1.0f - fabsf(pulse - i - 0.5f)); starLine(X[i], Y[i], X[i] + (X[i + 1] - X[i]) * g, Y[i] + (Y[i + 1] - Y[i]) * g, L * (0.75f + 0.25f * b)); if (b > 0.3f) starLine(X[i], Y[i] - 1, X[i + 1], Y[i + 1] - 1, L * b); }
    if (full > 0.0f) {
      for (auto &e : DGC_LINK) starLine(X[e[0]], Y[e[0]], X[e[0]] + (X[e[1]] - X[e[0]]) * full, Y[e[0]] + (Y[e[1]] - Y[e[0]]) * full, L * 0.8f);
      const int hx = (int)(X[9] + (X[11] - X[9]) * 0.45f + side * 3), hy = (int)(Y[9] + (Y[11] - Y[9]) * 0.5f); backBox(hx - 1, hy - 1, 3, 2, starCol(255, 120, 215, L * full));      // 眼睛
      for (int i = 0; i < 7; i++) for (int j = 0; j < 7; j++) {      // 沿著圓滑的曲線畫出淡淡的龍身，光跑過的地方亮起來
        const float u = j / 7.0f, u2 = u * u, u3 = u2 * u, c0 = -0.5f * u3 + u2 - 0.5f * u, c1 = 1.5f * u3 - 2.5f * u2 + 1, c2 = -1.5f * u3 + 2 * u2 + 0.5f * u, c3 = 0.5f * (u3 - u2); const int a = max(0, i - 1), d = min(7, i + 2);
        const int x = (int)(X[a] * c0 + X[i] * c1 + X[i + 1] * c2 + X[d] * c3), y = (int)(Y[a] * c0 + Y[i] * c1 + Y[i + 1] * c2 + Y[d] * c3), z = (int)((2.5f + 4.5f * min(1.0f, (i + u) / 3.0f)) * k); const float b = max(0.0f, 1.0f - fabsf(pulse - i - u) * 0.6f), m = L * full * (0.55f + 0.45f * b);
        const uint16_t c = starCol(52 + 90 * b, 26 + 40 * b, 112 + 110 * b, m); for (int r = -z; r <= z; r++) { const int w = z * riftArc[min(64, abs(r) * 64 / max(1, z))] / 255; backBox(x - w, y + r, w * 2 + 1, 1, c); }
      }
    }
  }
  for (int i = 0; i < N; i++) {
    if (fx == 0.0f && (i < 8 ? i >= (int)lit : full < 1.0f)) continue;
    const RGB &c = STAR_HUE[i % 3]; const float hit = max(0.0f, 1.0f - fabsf(pulse - i)), m = A * (0.75f + 0.25f * fastSin(t * 4 + i * 1.7f)) * (1.0f - fall); const int x = (int)X[i], y = (int)Y[i], z = (i < 8 ? 4 : 2) + (int)(hit * 3);
    cvFillRect(x - 1, y - 1, 3, 3, starCol(255, 250, 255, m)); backBox(x - z, y, z * 2 + 1, 1, starCol(c.r, c.g, c.b, m)); backBox(x, y - z, 1, z * 2 + 1, starCol(c.r, c.g, c.b, m));
  }
}
// 一圈往外擴的衝擊波，外圈帶著星星
static void drawShockRing(float x, float y, float q, float R) {
  if (q <= 0.0f || q >= 1.0f) return;
  const float r = R * (1.0f - (1.0f - q) * (1.0f - q)), m = 1.0f - q;
  for (int j = 0; j < 3; j++) { const float rr = r - j * 4.0f; if (rr < 2.0f) break; const int n = min(j ? 64 : 100, (int)(rr * 3.0f) + 8); const RGB &c = STAR_HUE[j]; const uint16_t k = j ? starCol(c.r, c.g, c.b, m * (1 - j * 0.28f)) : starCol(255, 240, 255, m); for (int i = 0; i < n; i++) { const float a = i * 6.2832f / n; backBox((int)(x + fastCos(a) * rr), (int)(y + fastSin(a) * rr * 0.72f), j ? 1 : 2, j ? 1 : 2, k); } }
  for (int i = 0; i < 16; i++) { const float a = i * 0.3927f + 0.2f, d = r * (0.72f + (i * 5 % 7) * 0.08f); const int px = (int)(x + fastCos(a) * d), py = (int)(y + fastSin(a) * d * 0.72f), z = q < 0.6f ? 2 : 1; const RGB &c = STAR_HUE[i % 3]; backBox(px - z, py, z * 2 + 1, 1, starCol(c.r, c.g, c.b, m)); backBox(px, py - z, 1, z * 2 + 1, starCol(255, 255, 255, m)); }
}
// 黑洞：後半圈的光盤、被彎到上下的光、黑色的中心、前半圈的光盤，外面的星塵一路轉進去
static void drawBlackHole(float cx, float cy, float r, float t) {
  if (r < 1.0f) return;
  if (!riftArc[0]) for (int i = 0; i <= 64; i++) riftArc[i] = (uint8_t)(255 * sqrtf(1.0f - i * i / 4096.0f));
  const float A = min(1.0f, r / (dgHolding() ? 3.0f : 12.0f));
  for (int k = 0; k < 14; k++) {                          // 星塵越靠近轉越快
    const float q = fmodf(t * 0.34f + k * 0.618f, 1.0f), u = 1.0f - q; const RGB &c = STAR_HUE[k % 3];
    for (int j = 0; j < 4; j++) { const float v = min(1.0f, u + j * 0.025f), d = r * 1.2f + (92.0f - r) * v * v, a = k * 2.4f + 5.2f * (1.0f - v) / (0.25f + v); backBox((int)(cx + fastCos(a) * d), (int)(cy + fastSin(a) * d * 0.62f), j ? 1 : 2, j ? 1 : 2, starCol(c.r, c.g, c.b, A * min(1.0f, q * 4) * (1 - j * 0.19f))); }
  }
  glowDisc((int)cx, (int)cy, (int)(r * 2.6f), {150, 60, 230}, 0.55f * A);
  const float R = r * 2.35f, H = r * 0.42f;
  static uint8_t dRad[33][9], dAng[33][9]; static bool dInit = false;      // 光盤四分之一塊：離中心多遠、在哪個角度
  if (!dInit) { dInit = true; for (int a = 0; a <= 32; a++) for (int b = 0; b <= 8; b++) { const float v = a / 32.0f, e = b / 8.0f; dRad[a][b] = (uint8_t)min(255.0f, sqrtf(v * v + e * e) * 160.0f); dAng[a][b] = (uint8_t)(atan2f(e, v + 0.001f) * 81.5f); } }
  uint16_t shade[8][4]; for (int i = 0; i < 8; i++) for (int j = 0; j < 4; j++) { const int hot = min(256, max(0, 230 - i * 44)); shade[i][j] = starCol(255, 70 + (170 * hot >> 8), 190 + (50 * hot >> 8), A * (0.62f + 0.127f * j)); }
  const int iR = (int)R, spin = (int)(t * 366.0f), eK = (int)(8 * 256 / (H + 0.01f));
  auto disk = [&](bool front) {
    for (int x = -iR; x <= iR; x++) {
      const int va = min(32, abs(x) * 32 / max(1, iR)), n = (int)(H * riftArc[va * 2]) / 255, y0 = (int)cy - x / 5;
      for (int j = 0; j <= n; j++) {
        const int e = min(8, j * eK >> 8), rad = dRad[va][e]; if (rad < 77 && !front) continue;
        const int an = x < 0 ? 128 - dAng[va][e] : dAng[va][e], w = (rad * 6 + an * 2 + (front ? -spin : spin)) & 255, tri = (w < 128 ? w : 255 - w) >> 5;      // 轉向我們的那一邊比較亮
        cvPixel((int)cx + x, front ? y0 + j : y0 - j, shade[min(7, rad >> 5)][x < 0 ? tri : max(0, tri - 1)]);
      }
    }
  };
  disk(false);
  cvFillCircle((int)cx, (int)cy, (int)(r * 1.38f), starCol(150, 60, 220, A)); cvFillCircle((int)cx, (int)cy, (int)(r * 1.24f), starCol(255, 150, 235, A)); cvFillCircle((int)cx, (int)cy, (int)(r * 1.10f), starCol(255, 240, 255, A));
  cvFillCircle((int)cx, (int)cy, (int)r, 0x0000);
  disk(true);
}
float holeSize(float T) { return (15.0f + 0.8f * fastSin(T * 5.0f)) * dgEase((T - HOLE_T0) / 1.3f); }
// 拖尾：記住尾巴走過的地方，畫成三色的星塵光帶，越舊越細越淡，一路往下掉星星
static void drawStarTrail(float t, float s) {
  const int M = 30; static float X[M], Y[M]; static uint8_t on[M]; static float last = 0.0f; static int seq = 0;
  if (t < last || t - last > 0.5f) { memset(on, 0, sizeof(on)); last = t - 0.05f; }
  const float tx = dgX[DG_N - 1], ty = dgY[DG_N - 1]; const bool show = !dgInRift() || (dgOut >= DG_N && !dgPast(tx, ty));
  while (t - last >= 0.05f) {
    last += 0.05f; seq++; memmove(X + 1, X, sizeof(X) - sizeof(X[0])); memmove(Y + 1, Y, sizeof(Y) - sizeof(Y[0])); memmove(on + 1, on, M - 1);
    if (on[1] && fabsf(tx - X[1]) + fabsf(ty - Y[1]) > 30.0f) memset(on, 0, sizeof(on));      // 瞬間移動：舊的尾跡不要連過去
    X[0] = tx; Y[0] = ty; on[0] = show;
  }
  const float gA = dgSplitA(), gc = VIEW_X0 + VIEW_W * 0.5f;
  for (int j = 1; j < M - 1; j++) {
    if (!on[j] || !on[j - 1] || !on[j + 1]) continue;
    const float q = j / (float)M, m = (1.0f - q) * (1.0f - 0.45f * q); float nx = Y[j + 1] - Y[j - 1], ny = X[j - 1] - X[j + 1]; const float l = fabsf(nx) + fabsf(ny); if (l < 0.8f) continue;      // 沒在游就沒有尾跡
    nx /= l; ny /= l; const float mv = min(1.0f, l * 0.35f), x = X[j], y = Y[j] + q * q * 7.0f; 
    for (int k = 0; k < 2; k++) {                         // 每一節留下兩顆，位置跟著那一節，不會跳；越舊散得越開、慢慢往下飄
      const uint32_t h = (uint32_t)((seq - j) * 2 + k) * 2654435761u; const float o = ((int)(h >> 27) - 15.5f) * (0.16f + 0.62f * q) * s, tw = 0.55f + 0.45f * fastSin(t * 6.0f + (h >> 20 & 63) * 0.1f), b = m * mv * tw; if (b < 0.06f) continue;
      const int px = (int)(x + nx * o), py = (int)(y + ny * o + 7.0f * q * q), kind = h >> 17 & 7, r = kind == 0 ? (q < 0.65f ? 3 : 2) : kind < 4 ? 1 : 0; const RGB &c = STAR_HUE[(h >> 13 & 15) % 3];
      auto star = [&](int sx, float e) {                  // 大星星十字發光、中星星小十字、其他是一點星塵
        const uint16_t w = starCol(c.r, c.g, c.b, e); if (r) { backBox(sx, py, 1, 1, starCol(255, 255, 255, e)); backBox(sx - r, py, r * 2 + 1, 1, w); backBox(sx, py - r, 1, r * 2 + 1, w); } else { const int z = q < 0.4f ? 2 : 1; backBox(sx, py, z, z, w); }
      };
      star(px, min(1.0f, b * 1.7f)); if (gA > 0.05f) star((int)(gc * 2.0f) - px, min(1.0f, b * 1.4f) * gA);
    }
  }
}
// 抱著黑洞的前爪：far = 比較遠的那隻，伸到黑洞前面那一側；另一隻在靠身體這一側
static void drawHoleArm(bool far, float s) {
  const float e = dgEatT, on = dgEase(e / 0.35f) * (1.0f - dgEase((e - EAT_T) / 0.45f)); if (on < 0.05f) return;
  float open = 1.0f; for (int n = 0; n < 3; n++) { const float q = (e - 0.40f - n * 0.55f) / 0.31f; if (q > 0.0f && q < 1.0f) open = 1.0f + 0.9f * fastSin(q * 6.283f); }      // 先張開再用力捏
  const float S = fastCos(dgFaceA) >= 0.0f ? 1.0f : -1.0f, g = dgHoleR * 1.38f + 2.0f + 4.0f * (open - 1.0f), d = far ? S : -S; const RGB *P = DRAGON_PAL[4];
  const float sx = dgX[7] + d * 4.0f, sy = dgY[7] + 4.0f * s, L = 12.0f * s; float vx = dgHoleX + d * g * 0.90f - sx, vy = dgHoleY - g * 0.35f - sy;
  const float len = sqrtf(vx * vx + vy * vy); if (len > L) { vx *= L / len; vy *= L / len; }      // 手臂最長就這樣，跟平常的腳差不多
  const float tx = sx + dgMix(d * 3.0f, vx, on), ty = sy + dgMix(7.0f, vy, on), ex = (sx + tx) * 0.5f + d * 3.0f, ey = (sy + ty) * 0.5f;
  const float dim = far ? 0.62f : 1.0f; const uint16_t edge = starCol(P[0].r, P[0].g, P[0].b, 1), body = starCol(P[2].r, P[2].g, P[2].b, dim), hi = starCol(P[3].r, P[3].g, P[3].b, dim), nail = starCol(255, 244, 205, far ? 0.8f : 1.0f);
  for (int pass = 0; pass < 2; pass++) for (int j = 0; j <= 14; j++) { const float u = j / 14.0f, v = 1 - u; const int x = (int)(sx * v * v + ex * 2 * u * v + tx * u * u), y = (int)(sy * v * v + ey * 2 * u * v + ty * u * u); if (pass) { cvFillRect(x - 1, y - 1, 2, 2, body); cvPixel(x, y - 1, hi); } else cvFillRect(x - 2, y - 2, 4, 4, edge); }
  const float base = atan2f(dgHoleY - ty, dgHoleX - tx);      // 爪子包著黑洞的邊緣
  for (int n = -1; n <= 1; n++) { const float a = base + n * 0.75f; const int x1 = (int)(tx + fastCos(a) * 5), y1 = (int)(ty + fastSin(a) * 5); cvLine((int)tx, (int)ty, x1, y1, nail); cvLine((int)tx, (int)ty + 1, x1, y1 + 1, nail); }
}
// 流星雨聚成黑洞：流星先斜斜落下，再被龍帶著捲向中間，聚成一顆光球，塌下去變成黑洞，後面的流星繼續被吸進去
static void drawMeteors(float cx, float cy, float T) {
  const float hole = holeSize(T), seed = 8.0f * dgEase((T - 2.7f) / 1.3f) * (1.0f - dgEase((T - HOLE_T0) / 0.4f));
  // 龍繞圈攪出來的漩渦：turn = 龍到現在一共轉了多少，流星就跟著轉多少，越靠近中間轉得越快
  static float lastT = 99.0f, lastA = 0.0f, turn = 0.0f, spin = 0.0f, aim[19], from[19]; static uint8_t st[19];
  const float a0 = atan2f((dgHY - cy) * 1.55f, dgHX - cx), dt = T - lastT;
  if (dt < 0.0f || dt > 0.5f) { memset(st, 0, sizeof(st)); turn = a0; spin = dgSide * 1.1f; }
  else if (dt > 0.0f) { if (dgWay == 0) spin += (constrain(dgWrap(a0 - lastA) / dt, -3.0f, 3.0f) - spin) * min(1.0f, dt * 4.0f); if (spin * dgSide < 0.8f) spin = dgSide * 0.8f; turn += spin * dt; }
  lastT = T; lastA = a0;
  const float FALL = 0.62f, SPIN = 2.3f;
  for (int k = 0; k < 19; k++) {
    const float age = T - 0.2f - k * 0.23f; if (age <= 0.0f || age >= FALL + SPIN + 0.35f) continue;
    if (!st[k]) { st[k] = 1; aim[k] = (dgWay == 0 ? a0 : turn) + spin * FALL - dgSide * (0.45f + (k % 4) * 0.95f); }      // 落在龍剛游過的地方
    if (st[k] == 1 && age >= FALL) { st[k] = 2; from[k] = turn; }
    const RGB &c = STAR_HUE[k % 3]; const float tx = cx + fastCos(aim[k]) * 72.0f, ty = cy + fastSin(aim[k]) * 46.0f, sx = tx + 34.0f + (k * 29 % 40), sy = VIEW_Y0 + 2;
    int px = 0, py = 0; bool have = false;
    for (int j = 0; j < 8; j++) {                         // 頭和尾巴都走同一條路，尾巴只是晚一點
      const float lag = j * 0.075f, v = age - lag; if (v <= 0.0f) break; int x, y; bool in = false;
      if (v < FALL || st[k] < 2) { const float e = min(1.0f, v / FALL); x = (int)(sx + (tx - sx) * e); y = (int)(sy + (ty - sy) * e); }      // 先斜斜落下
      else {                                              // 被龍帶著一圈圈轉進去
        const float w = min(1.0f, (v - FALL) / SPIN), r = 1.0f - w * fastSin(w * 1.5708f), a = aim[k] + (turn - from[k] - spin * lag) * (1.0f + 0.9f * w) + dgSide * 4.2f * w * w;
        x = (int)(cx + fastCos(a) * 72.0f * r); y = (int)(cy + fastSin(a) * 46.0f * r); in = v >= FALL + SPIN || (hole > 1.0f && 72.0f * r < hole * 1.3f);
      }
      const float b = 1.0f - j / 8.0f;
      if (!in && !j) { backBox(x - 3, y, 7, 1, TFT_WHITE); backBox(x, y - 3, 1, 7, TFT_WHITE); backBox(x - 1, y - 1, 3, 3, TFT_WHITE); }
      if (have && !in) { const uint16_t col = starCol(c.r + (255 - c.r) * b * 0.5f, c.g + (255 - c.g) * b * 0.5f, 255, b); const int n = max(1, max(abs(x - px), abs(y - py)) / 2), z = j < 4 ? 2 : 1; for (int i = 1; i <= n; i++) backBox(px + (x - px) * i / n, py + (y - py) * i / n, z, z, col); }
      px = x; py = y; have = !in;
    }
  }
  if (seed > 0.8f) {                                      // 流星聚成的光球
    glowDisc((int)cx, (int)cy, (int)(seed * 3.4f), {190, 110, 255}, 0.75f); const int r = (int)(seed + 0.6f * fastSin(T * 24.0f));
    cvFillCircle((int)cx, (int)cy, r + 1, starCol(255, 130, 230, 1.0f)); cvFillCircle((int)cx, (int)cy, r, TFT_WHITE);
  }
}
// 星空龍的告別：道別之後游到定位、揮爪撕開裂縫、整條游進去、裂縫合起來
static void starDeath(Fish &d, float dt, float cx, float cy, float s) {
  Rift &R = dgRift[0]; float p = d.dyingProgress; const float step = dt * 50.0f;
  if (dgStarStage == 0) { dgRiftReset(); dgStarStage = 1; dgStarWait = dgAfter = 0.0f; dgStarY = cy - 6.0f; dgStarSide = fastCos(dgHead) >= 0.0f ? 1.0f : -1.0f; }
  const float S = dgStarSide; R.x = cx + S * 44.0f; R.y = dgStarY; R.h = 46.0f; R.w = 23.0f;
  if (dgStarStage < 3) {
    static bool back = false; const float gap = (R.x - dgHX) * S; if (dgStarWait == 0.0f) back = gap < 64.0f;
    if (gap >= 66.0f) back = false; else if (gap < 36.0f && dgStarStage == 1) back = true;      // 游過頭就繞回去再來
    const float gx = back ? R.x - S * 92.0f : R.x, gy = back ? R.y + 16.0f : R.y; dgStarWait += dt;
    const bool ok = !back && fastCos(dgHead) * S > 0.88f && gap > 40.0f && fabsf(dgHY - R.y) < 50.0f;
    if (dgStarStage == 1) { if (p > 0.50f) p = 0.50f; if (ok || dgStarWait > 9.0f) { dgStarStage = 2; p = 0.50f; dgStarY = R.y = constrain(dgHY, cy - 20.0f, cy + 14.0f); } }
    else if (p > 0.665f) dgStarStage = 3;
    dgHead = dgWrap(dgHead + constrain(dgWrap(atan2f(gy - dgHY, gx - dgHX) - dgHead), -3.3f * dt, 3.3f * dt));
    dgSpeed += ((dgStarStage == 2 ? (gap > 44.0f ? 12.0f : 2.0f) : 58.0f) - dgSpeed) * min(1.0f, dt * 4.0f);
    dgHX = constrain(dgHX + fastCos(dgHead) * dgSpeed * dt, VIEW_X0 + 12.0f, VIEW_X1 - 12.0f); dgHY = constrain(dgHY + fastSin(dgHead) * dgSpeed * dt, VIEW_Y0 + 12.0f, VIEW_Y1 - 18.0f);
  } else {
    const float gx = R.x + S * DG_PAST - dgHX, gy = R.y - dgHY, l = sqrtf(gx * gx + gy * gy); dgSpeed += (64.0f - dgSpeed) * min(1.0f, dt * 4.0f); const float m = dgSpeed * dt;
    if (l > m && dgIn <= 0.0f) { dgHX += gx / l * m; dgHY += gy / l * m; if (p > 0.74f) p = 0.74f; }
    else if (dgIn < DG_N) { dgHX += gx; dgHY += gy; dgIn = min((float)DG_N, dgIn + 64.0f / (0.98f * s) * dt); if (p > 0.86f) p = 0.86f; if (dgIn >= DG_N) gagStart(R); }
    else for (const GagState &g : gagS) if (g.i >= 0 && g.p < 5 && !(g.p == 4 && g.t > 0.45f) && p > 0.872f) p = 0.872f;      // 等那條魚被踢出來，裂縫才合起來
  }
  for (GagState &g : gagS) if (g.i >= 0 && (!fishes[g.i].active || fishes[g.i].dying || fishes[g.i].corpse)) g.i = -1;
  R.open = (p < 0.530f ? 0.0f : 0.32f + 0.68f * dgEase((p - 0.585f) / 0.075f)) * (1.0f - dgEase((p - 0.88f) / 0.055f));
  dgCut = p < 0.530f || p > 0.70f ? 9.0f : -1.0f + (p - 0.530f) / 0.0225f;                       // 從上往下劃開，劃完才往兩邊張開
  if (p >= 0.935f && d.dyingProgress - dt / 12.0f < 0.935f) spawnDragonBurst(R.x, R.y);
  if (p >= 0.945f) { dgAfter += dt; if (dgAfter < 5.4f) p = 0.945f; }      // 裂縫合起來之後，水裡浮現龍的星座
  d.dyingProgress = p; d.turnScale = constrain(asinf(constrain(fastCos(dgHead), -1.0f, 1.0f)) / 1.5707963f, -1.0f, 1.0f); d.tailPhase += (0.16f + dgSpeed * 0.0020f) * step;
  const float k = min(1.0f, 0.10f * step); d.x += (dgX[20] - d.x) * k; d.y += (dgY[20] - d.y) * k;
  if (p >= 1.0f && (gagS[0].i >= 0 || gagS[1].i >= 0)) p = d.dyingProgress = 0.999f;      // 魚還在頭暈就等牠
  if (p >= 1.0f) { d.active = false; dgRiftReset(); dirtyNeedSave = true; }
}

// 大銀河：亮核、兩條清楚的旋臂、臂上粉紅色的星雲，斜斜地躺著
static void drawBigGalaxy(float cx, float cy, float A, float t, float big) {
  if (A < 0.05f) return;
  static uint8_t gR[33][17], gA[33][17], lg[256]; static bool ready = false;
  if (!ready) { ready = true; for (int a = 0; a <= 32; a++) for (int b = 0; b <= 16; b++) { const float v = a / 32.0f, e = b / 16.0f; gR[a][b] = (uint8_t)min(255.0f, sqrtf(v * v + e * e) * 160.0f); gA[a][b] = (uint8_t)(atan2f(e, v + 0.001f) * 40.75f); } for (int i = 0; i < 256; i++) lg[i] = (uint8_t)((int)(logf((i + 14) / 14.0f) * 168.0f) & 255); }
  const int st = big < 0.6f ? 1 : 2, R = (int)(76.0f * A * big), H = (int)(43.0f * A * big), spin = (int)(fmodf(t, 100.0f) * 76.8f); if (R < 6 || H < 4) return;
  uint16_t sh[8][4]; static const RGB IN = {255, 226, 160}, MID = {150, 200, 255}, OUT = {120, 84, 240};
  for (int i = 0; i < 8; i++) for (int j = 0; j < 4; j++) { const float u = i / 7.0f; const RGB &p = u < 0.35f ? IN : MID, &q = u < 0.35f ? MID : OUT; const float w = u < 0.35f ? u / 0.35f : (u - 0.35f) / 0.65f, m = A * (0.20f + 0.27f * j) * (1.0f - 0.35f * u); sh[i][j] = starCol((int)(p.r + (q.r - p.r) * w), (int)(p.g + (q.g - p.g) * w), (int)(p.b + (q.b - p.b) * w), m); }
  const uint16_t pink = starCol(255, 90, 170, A), white = starCol(255, 255, 255, A); uint8_t vx[160]; for (int x = 0; x <= R && x < 160; x++) vx[x] = min(32, x * 32 / R);
  const int icx = (int)cx, icy = (int)cy;
  auto put = [&](int gx, int gy, uint16_t c) {
    if (st == 2 && gx >= VIEW_X0 && gx < VIEW_X1 && gy >= VIEW_Y0 && gy < VIEW_Y1) { uint16_t *p = canvasBuf + gy * SCREEN_W + gx; const uint16_t sw = swap565(c); for (int r = 0; r < 2; r++, p += SCREEN_W) { if (!(p[0] | p[1])) { p[0] = p[1] = sw; continue; } if (!p[0]) p[0] = sw; if (!p[1]) p[1] = sw; } }
    else backBox(gx, gy, st, st, c);
  };
  for (int y = -H; y <= 0; y += st) {                     // 對面那一點的紋路一定一樣，算一次畫兩點
    const int e = min(16, -y * 16 / H);
    for (int x = -R; x <= R; x += st) {
      if (y == 0 && x > 0) break;
      const int v = vx[abs(x)], rad = gR[v][e]; if (rad > 160) continue;
      const int q = gA[v][e], an = x >= 0 ? (y >= 0 ? q : 256 - q) : (y >= 0 ? 128 - q : 128 + q);
      const int w = (an * 2 - lg[rad] - spin) & 255, tri = w < 128 ? w : 255 - w, fade = rad > 120 ? (rad - 120) >> 1 : 0;
      int lv = tri - fade > 104 ? 3 : tri - fade > 84 ? 2 : tri - fade > 62 ? 1 : tri - fade > 48 ? 0 : -1; if (rad < 34) lv = 3; else if (rad < 48) lv = max(lv, 1);
      if (lv < 0) continue;
      const uint16_t base = sh[min(7, rad / 21)][lv];
      for (int k = 0; k < (x || y ? 2 : 1); k++) {
        const int hsh = ((an + (k << 7) + (spin >> 1)) & 255) * 7 + rad * 13, sx = k ? -x : x, sy = k ? -y : y;
        put(icx + sx, icy + sy - sx / 4, lv == 3 && rad > 50 && hsh % 37 < 3 ? pink : lv >= 2 && hsh % 53 == 0 ? white : base);
      }
    }
  }
  glowDisc((int)cx, (int)cy, (int)(24 * A * (big < 0.6f ? 0.55f : big)), {255, 210, 130}, 0.75f * A);
  cvFillCircle((int)cx, (int)cy, max(1, (int)(7 * A * big)), starCol(255, 236, 180, A)); cvFillCircle((int)cx, (int)cy, max(1, (int)(4 * A * big)), white);
}
// 其他魚嚇得躲到角落發抖，打完才出來；回傳 true 代表這條魚正在躲
bool galHide(Fish &f, int idx, float step, float t) {
  if (!galScary() || f.species == SP_DRAGON) return false;
  static const int16_t PX[8] = {40, 208, 40, 208, 72, 176, 38, 210}, PY[8] = {176, 58, 58, 176, 200, 200, 116, 116};
  if (galSpot[idx] < 0) { float best = 1e9f; int pick = 0; for (int k = 0; k < 8; k++) { bool used = false; for (int n = 0; n < MAX_FISH; n++) used |= n != idx && galSpot[n] == k && fishes[n].active; if (used) continue; const float dx = PX[k] - f.x, dy = PY[k] - f.y, d = dx * dx + dy * dy + (k > 5 ? 9000.0f : 0.0f); if (d < best) { best = d; pick = k; } } galSpot[idx] = pick; }
  mating.active = false; f.sleeping = false;
  const float dx = PX[galSpot[idx]] - f.x, dy = PY[galSpot[idx]] - f.y, dist = sqrtf(dx * dx + dy * dy) + 0.01f;
  if (dist > 14.0f) {                                       // 快逃
    const float spd = 2.0f * constrain(dist / 26.0f, 0.4f, 1.0f); f.targetVx = dx / dist * spd;
    if (fabsf(dx) < 8.0f) f.vx += (f.targetVx - f.vx) * min(1.0f, 0.14f * step); else swimAlongSpine(f, 0.16f, step);
    f.vy += (dy / dist * spd - f.vy) * min(1.0f, 0.16f * step); f.effort += (1.0f - f.effort) * min(1.0f, 0.12f * step); f.tailPhase += 0.46f * step;
  } else {                                                  // 躲好了：看著中間發抖
    f.targetVx = galCX() > f.x ? 0.4f : -0.4f; f.vx += (constrain(dx * 0.06f, -0.5f, 0.5f) + fastSin(t * 42.0f + idx) * 0.75f - f.vx) * min(1.0f, 0.7f * step); f.vy += (constrain(dy * 0.06f, -0.5f, 0.5f) - f.vy) * min(1.0f, 0.12f * step);
    f.effort += (0.5f - f.effort) * min(1.0f, 0.06f * step); f.tailPhase += 0.30f * step;
  }
  f.x = constrain(f.x + f.vx * step, (float)(VIEW_X0 + 12), (float)(VIEW_X1 - 12)); f.y = max(WATER_SURFACE_Y + 18.0f, f.y + f.vy * step); f.baseY = f.depthGoal = constrain(f.y, WATER_SURFACE_Y + 24.0f, (float)(VIEW_Y1 - 48));
  return true;
}
static void drawArt(const char* const *art, int rows, float cx, float cy, float k, float lean, float t, bool hurt) {      // 照比例放大縮小的小圖
  const int cols = strlen(art[0]), W = max(1, (int)(cols * k)), H = max(1, (int)(rows * k)); static const RGB LT[4] = {{255, 80, 90}, {255, 220, 80}, {90, 255, 130}, {90, 190, 255}};
  for (int y = 0; y < H; y++) for (int x = 0; x < W; x++) {
    const char ch = art[y * rows / H][x * cols / W]; if (ch == '.') continue;
    uint16_t c; switch (ch) {
      case 'c': c = canvas.color565(70, 150, 190); break; case 'W': c = TFT_WHITE; break; case 'g': c = canvas.color565(110, 235, 90); break; case 'k': c = canvas.color565(10, 14, 20); break;
      case 's': c = canvas.color565(236, 240, 255); break; case 'S': c = canvas.color565(168, 176, 206); break; case 'd': c = canvas.color565(92, 92, 132); break; case 'e': c = canvas.color565(120, 255, 190); break; case 'r': c = canvas.color565(30, 90, 40); break;
      default: { const RGB &q = LT[(ch - '1' + (int)(t * 7.0f)) & 3]; c = canvas.color565(q.r, q.g, q.b); }
    }
    if (hurt && ((int)(t * 24.0f) & 1) && ch != 'k') c = TFT_WHITE;
    cvPixel((int)cx - W / 2 + x, (int)cy - H / 2 + y + (int)((x - W / 2) * lean), c);
  }
}
void drawGalFight(float t, bool layerFront) {
  const float cx = galCX(), cy = galCY();
  if (!layerFront) { drawBigGalaxy(cx, cy, galA, t, 1.0f); return; }
  for (auto &b : galShot) if (b.on) {
    const float l = sqrtf(b.vx * b.vx + b.vy * b.vy) + 0.01f, ux = b.vx / l, uy = b.vy / l;
    if (b.mine) { const int r = b.big ? 6 : 3; for (int k = 5; k > 0; k--) { const RGB &c = STAR_HUE[k % 3]; const float m = 1.0f - k * 0.16f; cvFillCircle((int)(b.x - ux * k * r), (int)(b.y - uy * k * r), max(1, r - k / 2), starCol(c.r, c.g, c.b, m)); } cvFillCircle((int)b.x, (int)b.y, r, canvas.color565(255, 190, 250)); cvFillCircle((int)b.x, (int)b.y, r / 2 + 1, TFT_WHITE); }
    else for (int w = -1; w <= 1; w++) cvLine((int)(b.x - ux * 11 - uy * w), (int)(b.y - uy * 11 + ux * w), (int)(b.x - uy * w), (int)(b.y + ux * w), w ? canvas.color565(40, 200, 90) : canvas.color565(220, 255, 220));
  }
  if (galScary()) for (int i = 0; i < MAX_FISH; i++) {      // 嚇到的魚：剛開始頭上一個驚嘆號，之後一直冒冷汗
    const Fish &f = fishes[i]; if (!f.active || f.corpse || f.dying || f.species == SP_DRAGON) continue; const float s = getFishScale(f), T = dgActT - GAL_OPEN; const int d = f.turnScale >= 0 ? 1 : -1, x = (int)(f.x + d * 7 * s), y = (int)(f.y - 21 * s);
    if (T < 1.3f) { cvFillRect(x - 1, y - 8, 4, 8, 0x0000); cvFillRect(x, y - 7, 2, 5, canvas.color565(255, 224, 70)); cvFillRect(x, y - 1, 2, 2, canvas.color565(255, 224, 70)); }
    else for (int k = 0; k < 2; k++) { const float q = fmodf(T * 1.1f + k * 0.5f + i * 0.23f, 1.0f); const int a = x + (k ? 7 : -8) * d, b = y + 4 + (int)(q * 11); if (q < 0.85f) { cvPixel(a, b - 1, canvas.color565(170, 230, 255)); cvFillRect(a - 1, b, 3, 2, canvas.color565(90, 190, 255)); cvPixel(a, b, TFT_WHITE); } }
  }
  if (galHitT < 0.5f) { const float q = galHitT / 0.5f; canvas.drawCircle((int)galHitX, (int)galHitY, (int)(4 + 14 * q), starCol(140, 255, 230, 1 - q)); canvas.drawCircle((int)galHitX, (int)galHitY, (int)(2 + 9 * q), starCol(220, 170, 255, 1 - q)); }
  if (ufoK > 0.12f && galLoseT < 2.4f) drawArt(UFO_ART, 12, ufoX + (ufoHit > 0.0f ? random(-2, 3) : 0), ufoY, ufoK * 1.5f, galLoseT >= 0.0f ? fastSin(galLoseT * 11.0f) * 0.7f : fastSin(t * 2.6f) * 0.14f, t, ufoHit > 0.0f);
  if (galLoseT > 0.25f && galLoseT < 3.3f) {                // 外星人彈出來，坐在泡泡裡揮白旗，最後也被吸回去
    const float u = galLoseT - 0.25f, up = dgEase(u / 0.6f), q = dgEase((u - 2.0f) / 1.0f), k = 1.0f - 0.9f * q; const float x = dgMix(dgMix(galLoseX, cx + (galLoseX - cx) * 0.55f, up), cx, q), y = dgMix(dgMix(galLoseY, cy - 40.0f, up) + fastSin(t * 5.0f) * 2.0f, cy, q); const int r = (int)(14 * k);
    if (r > 2) { canvas.drawCircle((int)x, (int)y, r, canvas.color565(130, 220, 255)); canvas.drawCircle((int)x, (int)y, r + 1, canvas.color565(50, 110, 160)); cvPixel((int)x - r / 2, (int)y - r / 2, TFT_WHITE); }
    drawArt(ALIEN_ART, 14, x - 2 * k, y + k, k, 0.0f, t, false);
    if (k > 0.4f) { const int px = (int)(x + 7 * k), py = (int)(y + 5 * k), top = (int)(y - 19 * k); cvLine(px, py, px, top, canvas.color565(190, 140, 90)); for (int i = 1; i <= (int)(13 * k); i++) cvVLine(px + i, top + iround(fastSin(q16(t * 11.0f - i * 0.55f)) * 1.6f), (int)(8 * k), i % 5 == 4 ? canvas.color565(200, 206, 222) : TFT_WHITE); }
  }
  if (galLoseT > 3.0f) drawShockRing(cx, cy, (galLoseT - 3.0f) / 1.2f, 90.0f);
}

void updateVoid(float dt) {
  if (dgVoidT <= 0.0f) return;
  dgVoidT = max(0.0f, dgVoidT - dt);
  static float wait = 0.0f; wait -= dt;
  for (auto &f : fishes) if (f.active && f.species == SP_DRAGON) {
    if (f.dying) dgVoidT = min(dgVoidT, 4.0f);              // 要離開了就先變回原來的樣子
    if (wait > 0.0f || dgHidden()) return;
    wait = 0.16f; const int i = random(4, DG_N - 6); if (voidAt(i) < 12) return;
    const float a = random(0, 628) * 0.01f, c = fastCos(a), e = fastSin(a); static const RGB K[3] = {{255, 190, 80}, {255, 70, 160}, {170, 90, 255}};
    spawnSparkleVel(dgX[i] + c * 13.0f, dgY[i] + e * 13.0f, -c * 0.55f, -e * 0.55f, K[random(0, 3)], 2, 20.0f, false);      // 旁邊的光點被身體吸進去
    return;
  }
  dgVoidT = 0.0f;
}

void drawDragonAura(const Fish &f, float t, bool layerFront) {
  const RGB *P = DRAGON_PAL[dgVar(f.variant)];
  uint16_t glow = canvas.color565(P[3].r, P[3].g, P[3].b);
  uint16_t boltCol = canvas.color565(P[5].r, P[5].g, P[5].b);
  float s = getFishScale(f);
  if (!layerFront && dgVar(f.variant) == 4) drawStarTrail(t, s);

  if (f.dying) {
    float p       = f.dyingProgress;
    float coil    = dgEase((p - 0.40f) / 0.16f);
    float tighten = dgEase((p - 0.48f) / 0.22f);
    float ascend  = constrain((p - 0.72f) / 0.28f, 0.0f, 1.0f);

    if (!layerFront) {
      if (dgVar(f.variant) != 4 && coil > 0.05f && ascend < 0.85f) {
        float ra = coil * (1.0f - constrain((ascend - 0.35f) / 0.45f, 0.0f, 1.0f));
        if (ra > 0.05f) {
          float rr = dgMix(36.0f, 23.0f, tighten) * s;
          uint16_t rc = canvas.color565((uint8_t)(P[3].r * 0.65f * ra), (uint8_t)(P[3].g * 0.65f * ra), (uint8_t)(P[3].b * 0.65f * ra));
          canvas.drawEllipse((int)f.x, (int)(f.y + 2), (int)rr, max(2, (int)(rr * dgMix(0.65f, 0.42f, tighten))), rc);
        }
      }
    }

    const bool star = dgVar(f.variant) == 4; const float gone = star ? dgEase((p - 0.62f) / 0.08f) : 0.0f;
    if (p < (star ? 0.70f : 0.92f)) {
      float pa = dgOrbit;
      if ((fastSin(pa) >= 0.0f) == layerFront) {
        float prx = dgMix(40.0f, 29.0f, tighten) * s;
        int px = (int)dgMix(f.x + fastCos(pa) * prx, dgRift[0].x, gone), py = (int)dgMix(f.y + fastSin(pa) * prx * 0.45f, dgRift[0].y, gone);
        int r = max(2, (int)(4.0f * s));
        canvas.drawCircle(px, py, r + 2 + (((int)(t * 8.0f)) & 1), glow);
        cvFillCircle(px, py, r, boltCol);
        cvFillCircle(px - 1, py - 1, r / 2, TFT_WHITE);
      }
    }

    if (!star) drawTornado(P, p, t, layerFront);
    else if (!layerFront) {
      drawRift(dgRift[0], t);
      if (dgAfter > 0.0f) { drawShockRing(dgRift[0].x, dgRift[0].y, dgAfter / 1.0f, 120.0f); drawConstellation(dgStarSide, t, 1.0f + (dgAfter - 1.1f) * 7.5f, dgEase((dgAfter - 2.0f) / 0.4f), 1.0f, (dgAfter - 2.4f) * 9.0f, constrain((dgAfter - 4.2f) / 1.2f, 0.0f, 1.0f), dgAfter / 1.05f, dgRift[0].x, dgRift[0].y, 0.74f); }
    }
    else { drawRiftSeam(t); drawStarClaw(dgRift[0], p, t); }
    if (layerFront && !(star && p > 0.66f) && p > 0.20f && chance((p > 0.44f) ? 2 : 4))
      spawnSparkleVel(f.x + random(-28, 29), f.y + random(-10, 26), 0.0f, -0.65f, P[3], (p > 0.60f) ? 3 : 2, 30.0f, false);
    return;
  }

  if (dgVar(f.variant) == 4) {                            // 星空龍：身上星星一閃一閃，三顆彗星拖著尾巴繞著飛
    if (dgAct == DA_HOLE && layerFront == dgHolding()) { if (layerFront) drawHoleArm(true, s); drawBlackHole(dgHoleX, dgHoleY, dgHoleR, t); if (layerFront) { drawHoleArm(false, s); drawShockRing(dgMouthX, dgMouthY, (dgEatT - EAT_T) / 0.7f, 52.0f); } else drawMeteors(dgHoleX, dgHoleY, dgActT); }
    if (!layerFront && dgAct == DA_STARS) {
      if (dgWay > 0 && dgWay < 8) { float x, y; dgStarPt(dgWay - 1, dgStarSide, x, y); starLine(x, y, dgHX, dgHY, 0.5f); }      // 還沒連好的那一段跟著龍頭
      const float T = dgWay < 8 ? 0.0f : dgCatchT; drawConstellation(dgStarSide, t, dgWay, dgEase((T - 0.1f) / 0.5f), 1.0f, T > 0.6f ? fmodf((T - 0.6f) * 8.0f, 13.0f) : -9.0f, constrain((T - 3.4f) / 1.2f, 0.0f, 1.0f), 1.0f, 0.0f, 0.0f, 1.0f);
    }
    if (dgAct == DA_GALAXY && !layerFront) drawGalFight(t, false);
    if (layerFront) for (int i = max(2, (int)dgIn + 1); i < min(DG_N - 6, (int)dgOut); i++) if (i % 3 == 2 && !dgPast(dgX[i], dgY[i])) { const float m = 0.5f + 0.5f * fastSin(t * (2.2f + i % 5 * 0.5f) + i * 1.9f); if (m < 0.35f) continue; const int x = (int)dgX[i] + (i * 7 % 5 - 2), y = (int)dgY[i] + (i * 11 % 7 - 3); const uint16_t w = canvas.color565((uint8_t)(255 * m), (uint8_t)(244 * m), (uint8_t)(255 * m)); cvPixel(x, y, w); if (m > 0.86f && i % 2) { cvHLine(x - 1, y, 3, w); cvVLine(x, y - 1, 3, w); } }
    static const RGB K[3] = {{255, 110, 210}, {110, 220, 255}, {206, 150, 255}};
    if (!dgHidden()) for (int k = 0; k < 3; k++) for (int j = 9; j >= 0; j--) {
      const float a = t * 2.1f + k * 2.0944f - j * 0.13f, sn = fastSin(a); if ((sn >= 0) != layerFront) continue; const float m = (1 - j * 0.095f) * (layerFront ? 1.0f : 0.6f), ox = fastCos(a) * 42 * s; const int x = (int)(f.x + ox), y = (int)(f.y + sn * 15 * s + ox * (k - 1) * 0.28f);
      if (j == 0) { cvHLine(x - 2, y, 5, TFT_WHITE); cvVLine(x, y - 2, 5, TFT_WHITE); } else cvFillRect(x, y, j < 4 ? 2 : 1, j < 4 ? 2 : 1, canvas.color565((uint8_t)(K[k].r * m), (uint8_t)(K[k].g * m), (uint8_t)(K[k].b * m)));
    }
  } else {
  // ★環繞龍身的動態閃電（取代原本的普通光環，前後分層交錯放電）
  float rx = 38.0f * s, ry = 17.0f * s;
  for (int k = 0; k < 2; k++) {
    float a1 = t * (3.2f + k * 0.7f) + f.phase + k * 3.14159f;
    float a2 = a1 + 1.25f;
    bool isFront = (fastSin((a1 + a2) * 0.5f) >= 0.0f);
    if (isFront != layerFront) continue;
    if ((((int)(t * 14.0f + k * 3)) % 3) != 0) {
      int x0 = (int)(f.x + fastCos(a1) * rx);
      int y0 = (int)(f.y + fastSin(a1) * ry);
      int x1 = (int)(f.x + fastCos(a2) * rx);
      int y1 = (int)(f.y + fastSin(a2) * ry);
      drawLightningBolt(x0, y0, x1, y1, 4, 4, layerFront ? glow : boltCol, layerFront ? TFT_WHITE : glow);
    }
  }

  }
  // 龍珠＋偶爾往龍身劈出一道閃電
  if (!layerFront) updateDragonPearl(f, t, s);
  else drawDragonBreath(f, t, s);
  if (!layerFront) { drawRift(dgRift[0], t); drawRift(dgRift[1], t); } else drawRiftSeam(t);
  if (dgHidden() || dgPast(dgPearlX, dgPearlY)) return;
  if ((dgPearlB > 0.3f || fastSin(dgOrbit) >= 0.0f) == layerFront) {
    int px = (int)dgPearlX, py = (int)dgPearlY;
    int r = max(2, (int)((4.0f + 1.6f * dgPearlB) * s));
    if (dgVar(f.variant) == 4 && voidAt(4) >= 8) {          // 黑洞形態：龍珠變成一顆小黑洞
      const int R = r + 6, turn = (int)(t * 20.0f);
      auto ring = [&](bool front) { for (int k = 0; k < 26; k++) { const float a = k * 0.12083f; const int x = px + (int)(fastCos(a) * R), y = py + (int)((front ? 1 : -1) * fastSin(a) * R * 0.34f) - (x - px) / 5; cvFillRect(x, y, 2, 1, voidRim(front ? k + turn : k - turn)); } };
      ring(false); cvFillCircle(px, py, r + 1, voidRim(8 + turn / 3)); cvFillCircle(px, py, r, 0x0000); ring(true); return;
    }
    if (dgPearlB > 0.3f) canvas.drawCircle(px, py, r + 5 + (((int)(t * 6.0f)) & 1), boltCol);
    canvas.drawCircle(px, py, r + 2 + (((int)(t * 8.0f)) & 1), glow);
    cvFillCircle(px, py, r, boltCol);
    cvFillCircle(px - 1, py - 1, r / 2, TFT_WHITE);
    if (layerFront && chance(8)) {
      drawLightningBolt(px, py, (int)f.x + random(-14, 15), (int)f.y + random(-6, 7), 4, 4, glow, TFT_WHITE);
    }
  }

  if (layerFront && chance(7))
    spawnSparkleVel(f.x + random(-28, 29), f.y + random(-10, 11), 0.0f, -0.35f, P[3], 2, 24.0f, false);
}

void spawnDragonBurst(float x, float y) {
  for (int k = 0; k < 20; k++) {
    float ang = k * (6.283185f / 20.0f), spd = 0.8f + (k % 3) * 0.45f;
    RGB col = (k % 2) ? RGB{255, 225, 120} : RGB{255, 255, 255};
    spawnSparkleVel(x, y, fastCos(ang) * spd, fastSin(ang) * spd - 0.3f, col, 4, 48.0f, false);
  }
}

// ================= 神龍告別（約 10 秒，餵一次就會一路演完：歸中 → 送別 → 盤身 → 螺旋飛昇） =================
float dgMournA[MAX_FISH];                                 // 每條魚送別時站在哪個方向
bool  dgMournFar[MAX_FISH];                               // 還在游過去的路上

void updateDragonDeath(Fish &d, float dt, float t) {
  static float waitT = 0.0f, ex = 0.0f, ey = 0.0f;
  static bool  there = false, coiling = false;
  float cx = VIEW_X0 + VIEW_W * 0.5f, cy = VIEW_Y0 + VIEW_H * 0.56f, s = getFishScale(d), step = dt * 50.0f;
  if (d.dyingProgress <= 0.0f) {
    dgHX = dgX[0]; dgHY = dgY[0]; dgHead = atan2f(dgY[0] - dgY[4], dgX[0] - dgX[4]); dgSpeed = 34.0f;
    waitT = 0.0f; there = coiling = false; dgDieOff = 0.0f; dgBreath = 0.0f; dgStarStage = 0;
    dgDieDir = ((dgHX - cx) * fastSin(dgHead) - (dgHY - cy) * fastCos(dgHead) >= 0.0f) ? 1.0f : -1.0f;   // 順著現在的方向繞進去
    // 每條魚分一個位置：平均圍一圈，照現在的方位排順序，大家就近游過去、不會互相穿過
    int   ord[MAX_FISH], n = 0;
    float at[MAX_FISH], sn = 0.0f, cs = 0.0f;
    for (int i = 0; i < MAX_FISH; i++) {
      dgMournA[i] = i * (6.283185f / MAX_FISH) + 0.45f; dgMournFar[i] = true;
      if (!fishes[i].active || fishes[i].dying || fishes[i].corpse || fishes[i].species == SP_DRAGON) continue;
      at[i] = atan2f(fishes[i].y - cy, fishes[i].x - cx);
      int k = n++;
      while (k > 0 && at[ord[k - 1]] > at[i]) { ord[k] = ord[k - 1]; k--; }
      ord[k] = i;
    }
    for (int k = 0; k < n; k++) { float a = at[ord[k]] - k * 6.283185f / n; sn += fastSin(a); cs += fastCos(a); }
    float off = atan2f(sn, cs + 0.0001f);
    for (int k = 0; k < n; k++) dgMournA[ord[k]] = off + k * 6.283185f / n;
  }
  // 龍游到了才開始（星空龍還要等魚圍過來），最多等 7 秒
  const bool star0 = dgVar(d.variant) == 4;
  bool ready = there;
  if (star0) for (int i = 0; i < MAX_FISH; i++)
    if (fishes[i].active && !fishes[i].dying && !fishes[i].corpse && fishes[i].species != SP_DRAGON && dgMournFar[i]) ready = false;
  waitT += dt;
  float np = d.dyingProgress + dt * ((d.dyingProgress > 0.16f && d.dyingProgress < 0.40f) ? 1.5f : 1.0f) / 12.0f;
  if (d.dyingProgress <= 0.16f && np > 0.16f && !ready && waitT < 7.0f) np = 0.16f;
  d.dyingProgress = np;
  float p = np, coil = dgEase((p - 0.40f) / 0.16f);
  const bool star = dgVar(d.variant) == 4;
  dgOrbit = dgWrap(dgOrbit + (1.8f + (star ? 0.0f : coil * 4.9f)) * dt);
  if (star && p >= 0.40f) { starDeath(d, dt, cx, cy, s); return; }

  if (p < 0.40f) {                           // 游到中間，繞著中心慢慢轉圈道別
    const float R = 31.0f * s;
    float rx = dgHX - cx, ry = dgHY - cy, r = sqrtf(rx * rx + ry * ry), a = atan2f(ry, rx) + dgDieDir * 0.7f;
    if (r < R + 9.0f) there = true;
    float gx = cx + fastCos(a) * R * 1.3f, gy = cy + fastSin(a) * R * 1.3f;                      // 圓周上前面一點的地方，追著它就會繞成圓
    float turn = constrain(dgWrap(atan2f(gy - dgHY, gx - dgHX) - dgHead), -3.3f * dt, 3.3f * dt);
    dgHead   = dgWrap(dgHead + turn);
    dgSpeed += ((there ? 54.0f * s : 74.0f) - dgSpeed) * min(1.0f, dt * 3.0f);
    dgHX = constrain(dgHX + fastCos(dgHead) * dgSpeed * dt, VIEW_X0 + 12.0f, VIEW_X1 - 12.0f);
    dgHY = constrain(dgHY + fastSin(dgHead) * dgSpeed * dt, VIEW_Y0 + 12.0f, VIEW_Y1 - 18.0f);
  } else {                                   // 接著同一個圈越盤越緊
    float rr = dgMix(31.0f, 21.0f, dgEase((p - 0.48f) / 0.22f)) * s;
    if (!coiling) { coiling = true; dgDieOff = dgDieDir * atan2f((dgHY - cy) / 0.88f, dgHX - cx) - dgDieSpin(p); }
    float a = dgDieDir * (dgDieSpin(p) + dgDieOff), hx = cx + fastCos(a) * rr, hy = cy + fastSin(a) * rr * 0.88f;
    if (ex == 0.0f && ey == 0.0f) { ex = dgHX - hx; ey = dgHY - hy; }
    dgHX = hx + ex * (1.0f - coil); dgHY = hy + ey * (1.0f - coil);
  }
  if (p < 0.40f) ex = ey = 0.0f;
  d.turnScale  = constrain(asinf(constrain(fastCos(dgHead), -1.0f, 1.0f)) / 1.5707963f, -1.0f, 1.0f);
  d.tailPhase += (0.16f + dgSpeed * 0.0020f) * step;

  if (p < 0.72f) {                           // 龍捲風、龍珠的中心跟著龍身，慢慢移到正中間
    float m = dgEase((p - 0.18f) / 0.18f), k = min(1.0f, 0.05f * step);
    d.x = dgMix(d.x + (dgX[20] - d.x) * k, cx, m);
    d.y = dgMix(d.y + (dgY[20] - d.y) * k, cy, m);
  } else {                                   // 盤旋衝出水面飛昇
    float ascend = constrain((p - 0.72f) / 0.28f, 0.0f, 1.0f);
    d.x = cx;
    d.y = cy - powf(ascend, 1.75f) * (cy + 92.0f);
    if (d.y > WATER_SURFACE_Y - 30.0f && d.y < WATER_SURFACE_Y + 55.0f && chance(3)) {
      spawnRipple(d.x + random(-16, 17), 38.0f);
      spawnSparkleVel(d.x + random(-18, 19), WATER_SURFACE_Y, random(-10, 11) * 0.1f, -0.95f, {220, 245, 255}, 3, 28.0f, false);
    }
  }
  if (p >= 1.0f) {
    spawnDragonBurst(d.x, WATER_SURFACE_Y + 4.0f);
    spawnRipple(d.x, 60.0f);
    d.active = false;
    dirtyNeedSave = true;
  }
}

// 其他魚圍在神龍身邊送別；回傳 true 代表這條魚正在送別
bool dragonMourn(Fish &f, int idx, float step, float t) {
  if (f.species == SP_DRAGON) return false;
  int di = -1;
  for (int i = 0; i < MAX_FISH; i++)
    if (fishes[i].active && fishes[i].dying && fishes[i].species == SP_DRAGON) { di = i; break; }
  if (di < 0) return false;

  Fish &d = fishes[di];
  float p = d.dyingProgress;
  if (dgVar(d.variant) != 4 && p <= 0.56f) return false;     // 普通龍：不圍觀，龍捲風來了才被捲起來
  mating.active = false;
  f.sleeping = false;

  float ang = dgMournA[idx];
  float cx = VIEW_X0 + VIEW_W * 0.5f, cy = VIEW_Y0 + VIEW_H * 0.56f;
  bool mourning = (p > 0.16f && p < 0.46f);
  float nuzzle = mourning ? max(0.0f, fastSin(t * 2.1f + idx * 1.7f)) : 0.0f;   // 輕輕蹭一下
  float backOff = (p < 0.46f) ? 1.0f : dgMix(1.0f, 1.15f, dgEase((p - 0.46f) / 0.16f)); // 盤身時略退開騰出空間
  float ox = fastCos(ang), oy = fastSin(ang);
  float tx = cx + ox * (76.0f * backOff - nuzzle * 20.0f);
  float ty = cy + oy * (50.0f * backOff - nuzzle * 12.0f) + (mourning ? 3.0f : 0.0f);
  const bool star = dgVar(d.variant) == 4;
  if (star && p > 0.42f) { tx = cx + (ox * dgStarSide >= 0.0f ? dgStarSide * 90.0f : -dgStarSide * 78.0f); ty = cy + oy * 58.0f; }      // 退到兩邊，看著裂縫
  else if (p > 0.56f) { swirlFish(f, idx, p, cx, t, step); return true; }      // 龍捲風來了，跟著被捲起來
  if (!star && p > 0.50f && fabsf(tx - cx) < 52.0f) tx = cx + ((ox >= 0.0f) ? 52.0f : -52.0f);                   // 讓開中間
  tx = constrain(tx, VIEW_X0 + 18.0f, VIEW_X1 - 18.0f);
  ty = constrain(ty, WATER_SURFACE_Y + 20.0f, (float)(VIEW_Y1 - 22));

  float dx = tx - f.x, dy = ty - f.y, dist = sqrtf(dx * dx + dy * dy);
  if (dist > 34.0f) dgMournFar[idx] = true;
  else if (dist < 10.0f) dgMournFar[idx] = false;
  float slow = (getLifeStage(f) == 4 && !goesHome(f)) ? 0.75f : 1.0f;
  if (dgMournFar[idx]) {                                                         // 朝著要去的地方游：先轉身再往前，快到了才慢下來
    float spd = 1.55f * slow * constrain(dist / 26.0f, 0.45f, 1.0f);
    f.targetVx = dx / dist * spd;
    if (fabsf(dx) < 8.0f) f.vx += (f.targetVx - f.vx) * min(1.0f, 0.14f * step);
    else swimAlongSpine(f, 0.14f, step);
    f.vy += (dy / dist * spd - f.vy) * min(1.0f, 0.16f * step);
    f.effort    += (1.0f - f.effort) * min(1.0f, 0.12f * step);
    f.tailPhase += 0.40f * slow * step;
  } else {                                                                       // 到了：面向神龍，小小地前後游動
    if (fabsf(cx - f.x) > 4.0f) f.targetVx = (cx > f.x) ? 0.4f : -0.4f;
    f.vx += (constrain(dx * 0.06f, -0.6f, 0.6f) - f.vx) * min(1.0f, 0.12f * step);
    f.vy += (constrain(dy * 0.06f, -0.6f, 0.6f) - f.vy) * min(1.0f, 0.12f * step);
    f.effort    += (0.35f - f.effort) * min(1.0f, 0.06f * step);
    f.tailPhase += (mourning ? 0.12f : 0.18f) * step;
  }
  f.x = constrain(f.x + f.vx * step, (float)(VIEW_X0 + 12), (float)(VIEW_X1 - 12));
  f.y = max(WATER_SURFACE_Y + 18.0f, f.y + f.vy * step);
  f.baseY = f.depthGoal = constrain(f.y, WATER_SURFACE_Y + 24.0f, (float)(VIEW_Y1 - 48));       // 演完從這裡接著游，不會滑回原來的深度

  if (mourning && chance(18))                                            // 眼淚
    spawnSparkleVel(f.x + (f.turnScale > 0 ? 14 : -14), f.y, 0.0f, 0.55f, {90, 190, 255}, 2, 26.0f, false);
  if (mourning && nuzzle > 0.85f && chance(8)) spawnHeart(f.x, f.y - 14);
  return true;
}

// ================= 限定魚：特效、動作、轉身厚度 =================
LimFx   limFx[3];             // 0 = 節日魚、1 和 2 = 季節魚（平常只有一條）
extern float snowX, crabSnowT; void drawSnowPile(int cx, int w, int h); void snowBallStep(const Fish &f, float d, float was, float a); bool updateCrabSnow(float dt);
LimFx  *limNow    = nullptr;  // 現在畫的這條魚的特效狀態
int     limLeave  = -1;       // 新的節日到了，正在游走的上一個節日的魚
bool    sharkOn   = false;    // 鯊魚嘉賓在不在
int     iceTarget = -1;       // 冰魚正在瞄準的魚
float   iceHold[MAX_FISH];    // 每條魚還要被凍住幾秒
const float ICE_HOLD_SEC = 3.6f;
float   limLid = 0.0f, limLidA = 0.0f;   // 彩蛋魚把自己打開多少、動作做到哪裡
float   limStill  = 0.0f;     // 孔明燈魚飛起來：身體、尾巴、鰭停下來多少（1 = 完全不擺）
float   limSplit  = 0.0f;     // 骷髏魚的骨頭動作做到哪裡（0 = 沒在做）
const float LIM_ACT_SEC = 2.5f, LIM_KOI_SEC = 5.0f, LIM_SNOW_SEC = 4.8f, LIM_CAKE_SEC = 5.0f, LIM_LAMP_SEC = 5.0f, LIM_EGG_SEC = 5.0f, LIM_RACE_SEC = 5.0f, LIM_BONE_SEC = 4.0f;           // 動作做多久；抽籤要久一點才看得清楚
static const float LIM_GAP[13]  = {0.34f, 0.45f, 0.62f, 0.29f, 0.42f, 0.38f, 0.50f, 0.0f, 0.83f, 0.50f, 0.42f, 0.36f, 0.0f};   // 每隔幾秒冒一個
static const float LIM_LIFE[13] = {2.1f,  1.7f,  2.2f,  0.8f,  1.9f,  1.3f,  2.4f,  0.0f, 2.4f,  2.4f,  2.6f, 2.0f,  0.0f};
static inline float limLife(uint8_t sp) { return sp == SP_ICE ? 2.4f : sp > SP_DRAGON ? LIM_LIFE[sp - SP_SKELETON] : 0.0f; }

static uint16_t limCol(float r, float g, float b, float m) { m = constrain(m, 0.0f, 1.0f); const uint16_t c = canvas.color565((uint8_t)(r * m), (uint8_t)(g * m), (uint8_t)(b * m)); return gildAmt ? gildCol(c) : c; }
static inline bool tankView(int x, int y) { return x >= VIEW_X0 && x <= VIEW_X1 && y >= VIEW_Y0 && y <= VIEW_Y1; }
// 只畫在還沒有東西的地方 = 在後面
static inline void backPix(int x, int y, uint16_t c) { if (tankView(x, y) && canvasBuf[y * SCREEN_W + x] == 0) canvasBuf[y * SCREEN_W + x] = swap565(gildAmt ? gildCol(c) : c); }
static void backBox(int x, int y, int w, int h, uint16_t c) {
  uint16_t sw = swap565(gildAmt ? gildCol(c) : c);
  int xa = max(x, VIEW_X0), xb = min(x + w - 1, VIEW_X1), ya = max(y, VIEW_Y0), yb = min(y + h - 1, VIEW_Y1);
  for (int j = ya; j <= yb; j++) { uint16_t *p = canvasBuf + j * SCREEN_W + xa; for (int i = xa; i <= xb; i++, p++) if (*p == 0) *p = sw; }
}
// 柔柔的一團光，全部用整數算
static void glowDisc(int cx, int cy, int R, RGB c, float peak) {
  if (R < 2 || peak <= 0.03f) return;
  const int L = 7; int th[L]; uint16_t col[L][2];
  for (int i = 0; i < L; i++) { th[i] = R * R * (i + 1) * (i + 1) / (L * L); float m = peak * (1.0f - i / (float)L); col[i][0] = swap565(limCol(c.r, c.g, c.b, m)); col[i][1] = swap565(limCol(c.r, c.g, c.b, m * 0.90f)); }
  for (int y = max(-R, VIEW_Y0 - cy); y <= min(R, VIEW_Y1 - cy); y++) {
    int l = 0; uint16_t *row = canvasBuf + (cy + y) * SCREEN_W + cx;
    for (int x = 0, d = y * y; x <= R; d += 2 * x + 1, x++) {
      while (l < L && d > th[l]) l++;
      if (l >= L) break;
      const uint16_t c2 = col[l][(x ^ y) & 1];
      if (cx + x >= VIEW_X0 && cx + x <= VIEW_X1 && row[x] == 0) row[x] = c2;
      if (cx - x >= VIEW_X0 && cx - x <= VIEW_X1 && row[-x] == 0) row[-x] = c2;
    }
  }
}
// 死神的霧（參考 Growtopia 的 Apocalypse Scythe）：貼在下面、扁扁的一團綠霧，邊緣像刷毛一絲一絲，冒出來、往外飄、淡掉
static void drawWisp(const LimP &p, float s, bool front) {
  static uint8_t tex[64]; if (!tex[0]) for (int i = 0; i < 64; i++) tex[i] = (uint8_t)(184 + 71 * sinf(i * 6.2831853f * 5 / 64));
  float u = p.q / 2.1f, m = min(1.0f, u * 6) * min(1.0f, (1 - u) * 1.9f) * (front ? 0.66f : 1.0f);
  if (m <= 0.05f) return;
  int k = p.k; float an = k * 2.4f, side = fastCos(an), dep = fastSin(an);     // 繞著魚一圈冒出來：dep > 0 在前面、< 0 在後面
  float rx = (17 + 13 * u) * s, ry = (7.5f + 3.5f * u) * s;
  int cx = (int)(p.x + side * (24 + 14 * u) * s - p.fx * u * 8), cy = (int)(p.y + (11 + 6 * dep - u * 8) * s), H = (int)ry;
  uint16_t fog = canvas.color565(38, 214, 124); if (gildAmt) fog = gildCol(fog); uint16_t solid[9]; for (int i = 0; i < 9; i++) solid[i] = swap565(mix565(0, fog, i * 4));
  static uint8_t arc[65]; if (!arc[0]) for (int i = 0; i <= 64; i++) arc[i] = (uint8_t)(255 * sqrtf(1.0f - i * i / 4096.0f));
  const int rx8 = (int)(rx * 256.0f), iv = (int)(256.0f / ry), m8 = (int)(m * 256.0f), edge = max(1, (int)(rx * 0.55f)), rec = 65536 / edge, drift = (int)(side * u * 5);
  for (int y = max(-H, VIEW_Y0 - cy); y <= min(H, VIEW_Y1 - cy); y++) {
    uint32_t h = (uint32_t)(y * 37 + k * 91) * 2654435761u;
    const int v8 = min(256, abs(y) * iv), W = (int)((((uint32_t)rx8 * arc[v8 >> 2]) >> 8) * (169 + ((h >> 24) * 87 >> 8)) >> 16);
    int x0 = cx + ((int)(h >> 16 & 15) - 8) / 2 + drift, amp = m8 * (256 - (90 * v8 >> 8)) >> 8, to = h >> 8 & 63;
    uint16_t *row = canvasBuf + (cy + y) * SCREEN_W;
    for (int x = max(-W, VIEW_X0 - x0); x <= min(W, VIEW_X1 - x0); x++) {
      uint16_t &d = row[x0 + x]; if (!front && d) continue;
      int e = min(edge, W + 1 - abs(x)) * rec >> 8, a = ((amp * e >> 8) * tex[(x + to) & 63] + 4096) >> 13;
      if (a <= 0) continue; if (a > 8) a = 8;
      d = d ? swap565(mix565(swap565(d), fog, a * 4)) : solid[a];
    }
  }
}
// 彩蛋魚打開後，裡面探出頭來的小雞：畫在下半身的後面
static void drawEggSurprise(int x, int y, int w, float open, float a, bool flip) {
      static const char *const CHICK[12] = {"....1.1....", ".....1.....", "...11111...", "..1111111..", ".111111111.", ".113111311.", ".111122111.", ".141222141.", ".111111111.", "11111111111", ".111111111.", "..1111111.."};
      const uint16_t in1 = canvas.color565(120, 52, 84), in2 = canvas.color565(255, 214, 110); int h = (int)(5 * open);
  for (int k = -h; k <= h; k++) { int q = w - abs(k) * 2; cvFillRect(x - q, y + k, q * 2, 1, abs(k) < h - 1 ? in1 : in2); }      // 蛋身裡面
  float up = constrain((a - 0.26f) / 0.12f, 0.0f, 1.0f) * constrain((0.84f - a) / 0.08f, 0.0f, 1.0f); if (up <= 0) return;
  static const uint16_t C[4] = {canvas.color565(255, 222, 70), canvas.color565(255, 140, 40), canvas.color565(40, 26, 30), canvas.color565(255, 160, 130)};
  int py = y + 12 - (int)(26 * up * (2 - up)) - (int)(up >= 1 ? 2.5f * fabsf(fastSin(a * 36)) : 0); if (a > 0.5f && a < 0.66f) flip = !flip;      // 探頭、左右看
  for (int r = 0; r < 12; r++) for (int c = 0; CHICK[r][c]; c++) if (CHICK[r][c] != '.') { if (py + r * 2 > y + 6) break; cvFillRect(x + ((flip ? 10 - c : c) - 5) * 2 - 1, py + r * 2, 2, 2, C[CHICK[r][c] - '1']); }
}
static void fillDisc(int cx, int cy, int rx, int ry, uint16_t c) {
  if (rx == ry && rx >= 0 && rx < 16) {                   // 常用的小圓先算好一次
    static uint8_t half[16][16]; static uint16_t done = 0;
    if (!(done >> rx & 1)) { done |= 1 << rx; for (int y = 0; y <= rx; y++) half[rx][y] = (uint8_t)(rx * sqrtf(1.0f - (float)(y * y) / (rx * rx + 1))); }
    for (int y = -rx; y <= rx; y++) { const int h = half[rx][abs(y)]; cvFillRect(cx - h, cy + y, h * 2 + 1, 1, c); }
    return;
  }
  for (int y = -ry; y <= ry; y++) { int h = (int)(rx * sqrtf(1.0f - (float)(y * y) / (ry * ry + 1))); cvFillRect(cx - h, cy + y, h * 2 + 1, 1, c); } }
static void drawCoin(int x, int y, float a, float m) {
  int w = (int)(fabsf(fastCos(a)) * 3.4f);
  for (int d = -3; d <= 3; d++) { int h = abs(d) == 3 ? w * 6 / 10 : w; cvFillRect(x - h, y + d, h * 2 + 1, 1, limCol(255, 196, 30, m)); }
  if (w >= 2) { cvFillRect(x - 1, y - 1, 2, 3, limCol(150, 84, 0, m)); cvVLine(x - w, y - 1, 3, limCol(255, 246, 170, m)); }
}
static void drawMapleLeaf(int x, int y, int w, float m) {      // 三片尖的楓葉，帶一根葉柄
  static const uint8_t R[2][6] = {{0x08, 0x1C, 0x5D, 0x7F, 0x3E, 0x1C}, {0x10, 0x18, 0x5D, 0x7F, 0x3E, 0x1C}};
  uint16_t c = limCol(240, 92, 30, m), d = limCol(170, 80, 30, m);
  for (int r = 0; r < 6; r++) for (int b = 0; b < 7; b++) if (R[w][r] >> b & 1) giPixel(x + 3 - b, y - 3 + r, c);
  giPixel(x, y + 3, d); giPixel(x + w, y + 4, d);
}
static void drawPetal(int x, int y, int w, float m) { cvFillRect(x, y, 4 - w, 2, limCol(255, 160, 196, m)); giPixel(x + 1, y - 1 + w * 3, limCol(255, 214, 228, m)); }
static void drawFlake(int x, int y, int r, float m) {
  uint16_t c = limCol(224, 244, 255, m); cvHLine(x - r, y, r * 2 + 1, c); cvVLine(x, y - r, r * 2 + 1, c);
  if (r > 1) { giPixel(x - 1, y - 1, c); giPixel(x + 1, y + 1, c); giPixel(x + 1, y - 1, c); giPixel(x - 1, y + 1, c); }
}
static void drawGift(int x, int y, int k, float m) {
  static const RGB BOX[3] = {{226, 44, 52}, {40, 170, 90}, {70, 130, 235}}, RIB[3] = {{255, 224, 90}, {255, 90, 90}, {255, 255, 255}};
  const RGB &b = BOX[k % 3], &r = RIB[k % 3]; uint16_t c = limCol(r.r, r.g, r.b, m);
  cvFillRect(x - 3, y - 2, 7, 6, limCol(b.r, b.g, b.b, m)); cvVLine(x, y - 2, 6, c); cvHLine(x - 3, y, 7, c); giPixel(x - 1, y - 3, c); giPixel(x + 1, y - 3, c); giPixel(x - 2, y - 4, c); giPixel(x + 2, y - 4, c);
}
static void drawEnvelope(int x, int y, float m) { cvFillRect(x - 2, y - 3, 5, 7, limCol(224, 34, 40, m)); cvHLine(x - 2, y - 1, 5, limCol(150, 14, 24, m)); cvFillRect(x - 1, y, 3, 2, limCol(255, 214, 70, m)); }   // 紅包
static void drawBang(int x, int y, float q, int k) {               // 鞭炮炸開：q 0～1
  if (q <= 0 || q >= 1) return;
  float r = 2 + 9 * sqrtf(q), m = 1.2f - q; uint16_t c = k & 1 ? limCol(255, 214, 80, m) : limCol(255, 90, 50, m);
  if (q < 0.35f) cvFillRect(x - 1, y - 1, 3, 3, limCol(255, 255, 220, 1));
  for (int i = 0; i < 8; i++) { float an = i * 0.7853982f + k; cvFillRect(x + (int)(fastCos(an) * r), y + (int)(fastSin(an) * r), 2, 2, c); }
}
// 錦鯉抽籤：籤筒正著搖 → 籤從上面跳出來、筒消失 → 籤落在魚前面 → 打開是「大吉」
static void drawOmikuji(int x, int y, float a) {               // x、y = 魚的正前方，a = 動作做到哪裡
  x = constrain(x, VIEW_X0 + 18, VIEW_X1 - 18);
  auto stick = [&](int sx, int sy, int h) { cvFillRect(sx - 2, sy - h / 2 - 1, 5, h + 2, canvas.color565(120, 78, 40)); cvFillRect(sx - 1, sy - h / 2, 3, h, canvas.color565(250, 224, 170)); cvFillRect(sx - 1, sy - h / 2, 3, 4, canvas.color565(230, 50, 50)); };
  const float rise = constrain((a - 0.16f) / 0.14f, 0.0f, 1.0f), fly = constrain((a - 0.30f) / 0.16f, 0.0f, 1.0f);
  const float sh = a < 0.30f ? fastSin(a * 95) : 0.0f; const int cy = y + 2 - (int)(fabsf(sh) * 3);
  if (a < 0.46f && fly <= 0) { int o = (int)(sh * -14 * 0.35f); stick(x + o, cy - 8 - (int)(rise * 13), 18); }      // 先畫籤，筒蓋在前面，看起來是從筒口冒出來
  if (a < 0.40f) {
    float in = min(1.0f, a * 12) * min(1.0f, (0.40f - a) * 14); uint16_t red = limCol(206, 36, 44, in), dk = limCol(140, 16, 30, in), gold = limCol(255, 206, 80, in), wood = limCol(226, 190, 130, in), hole = limCol(70, 14, 22, in);
    if (rise < 1 || fly > 0) for (int k = -1; k <= 1; k += 2) cvFillRect(x + k * 5 - 1 + (int)(sh * -13 * 0.35f), cy - 16 - (k > 0 ? 2 : 0), 2, 6, wood);        // 筒裡其他的籤
    for (int r = -12; r <= 12; r++) { int o = (int)(sh * r * 0.35f); cvHLine(x - 8 + o, cy + r, 17, r == -12 ? hole : (r < -9 || r > 9) ? gold : red); if (r >= -9 && r <= 9) { cvHLine(x - 8 + o, cy + r, 3, dk); giPixel(x + 4 + o, cy + r, gold); } }
  }
  if (a < 0.30f) return;
  if (a < 0.52f) {                                            // 跳起來翻一圈，落在魚前面，輕輕彈一下
    float q = fly, b = constrain((a - 0.46f) / 0.05f, 0.0f, 1.0f), an = q * 6.2831853f; int sx = x, sy = (int)(y - 19 + 19 * q - 30 * fastSin(q * 3.14159f) - 4 * fastSin(b * 3.14159f));
    if (q >= 1) stick(sx, sy, 18);
    else { float cs = fastCos(an), sn = fastSin(an); for (int o = -1; o <= 1; o++) { int ox = (int)(o * cs), oy = (int)(o * sn); cvLine((int)(sx + sn * 9) + ox, (int)(sy - cs * 9) + oy, (int)(sx - sn * 9) + ox, (int)(sy + cs * 9) + oy, canvas.color565(250, 224, 170)); } cvFillRect((int)(sx + sn * 8) - 1, (int)(sy - cs * 8) - 1, 3, 3, canvas.color565(230, 50, 50)); }
    return;
  }
  static const uint16_t W[17] = {0x010, 0x010, 0x1FF, 0x010, 0x028, 0x044, 0x082, 0x101,                         // 大
                                 0x010, 0x1FF, 0x010, 0x0FE, 0x000, 0x0FE, 0x082, 0x082, 0x0FE};                // 吉
  float o = min(1.0f, (a - 0.52f) * 11) * min(1.0f, (1.0f - a) * 16); if (o < 0.04f) return;
  const int hw = 1 + (int)(11 * o), hh = 9 + (int)(13 * o), top = y - hh;                      // 從一支籤往兩邊打開
  const uint16_t paper = canvas.color565(255, 248, 232), edge = canvas.color565(224, 54, 54), ink = canvas.color565(200, 22, 32), bar = canvas.color565(255, 206, 80);
  cvFillRect(x - hw, top, hw * 2 + 1, hh * 2, paper); cvVLine(x - hw, top, hh * 2, edge); cvVLine(x + hw, top, hh * 2, edge);
  for (int r = 0; r < 17; r++) { int yy = y - 18 + r * 2 + (r > 7 ? 3 : 0); if (yy < top + 2 || yy + 2 > top + hh * 2 - 1) continue; for (int c = 0; c < 9; c++) if ((W[r] >> (8 - c) & 1) && abs(c * 2 - 8) + 2 < hw) cvFillRect(x - 9 + c * 2, yy, 2, 2, ink); }
  cvFillRect(x - hw - 2, top - 2, hw * 2 + 5, 3, bar); cvFillRect(x - hw - 2, top + hh * 2 - 1, hw * 2 + 5, 3, bar);        // 上下兩根軸
}
static void drawMiniLamp(int x, int y, float m) { backBox(x - 3, y - 4, 7, 4, limCol(214, 84, 30, m)); backBox(x - 2, y, 5, 3, limCol(255, 160, 60, m)); backBox(x - 1, y + 3, 3, 1, limCol(255, 240, 160, m)); }

// 魚身外圍的一圈光：回傳有幾格寬
static int limGlow(uint8_t sp, float t, RGB &c, float &amp) {
  float e = limNow ? fastSin(limNow->a * 3.14159f) : 0.0f;
  switch (sp) {
    case SP_SKELETON: c = {40, 255, 70};   amp = 0.85f + 0.15f * fastSin(t * 4); return 3;
    case SP_FORTUNE:  c = {255, 170, 30};  amp = 0.45f; return 2;
    case SP_NIAN:     c = {255, 110, 30};  amp = 0.45f + 0.35f * e; return 2;
    case SP_SANTA:    c = {255, 80, 70};   amp = 0.45f; return 2;
    case SP_SNOW:     c = {130, 210, 255}; amp = 0.55f; return 2;
    case SP_SKYLAMP:  c = {255, 140, 40};  amp = 0.50f + 0.35f * e + 0.08f * fastSin(t * 8); return 2;
  }
  return 0;
}
// 轉身時每一格最多能有多厚：0 = 薄薄一片（鰭、尾巴、耳朵、肋骨、槳）、99 = 照身體的圓形算、100 以上 = 就是那個厚度（方的燈身）
static int limThickCalc(uint8_t sp, int r, int c, char ch) {
  if (c < (sp == SP_FIREFLY ? 5 : 7) || sp == SP_SKYLAMP || sp == SP_EGGFISH) return 0;
  switch (sp) {
    case SP_SKELETON:   if (c >= 17 && r <= 12) return 99; return (r == 8 || r == 9) ? 1 : 0;
    case SP_FORTUNE:    if (r <= 4) return 2; if (ch == '4') return r == 5 ? 3 : (c > 20 ? 1 : 2); return r >= 14 ? 0 : 99;
    case SP_NIAN:       if (r <= 3) return c < 17 ? 0 : r == 3 ? 4 : 1; if (r >= 14) return ch == '3' ? 0 : 3; return 99;
    case SP_SANTA:      if (r <= 4) return c < 12 ? 1 : 3; if (r >= 14) return ch == '1' && c > 16 ? 1 : 0; return (ch == '1' || ch == '2') && c >= 16 ? (r >= 13 ? 2 : c > 21 ? 2 : 4) : 99;
    case SP_RABBIT:     return (r <= 4 || r >= 14 || (r == 5 && c < 14)) ? 0 : 99;
    case SP_DRAGONBOAT: return (r >= 12 || (c < 16 && (ch == '9' || ch == '8')) || ch == '3') ? 0 : r <= 3 ? 1 : 99;
    case SP_KOI:        return ch == '8' ? 0 : 99;
    case SP_FIREFLY:    return ch == '1' ? 0 : 99;
    case SP_MAPLE:      return (c < 9 || ch == '2' || r <= 4 || r >= 13) ? 0 : 99;
    case SP_SNOW:       return (c < 8 || r <= 3 || r >= 13) ? 0 : 99;
  }
  return 99;
}

static inline int limThick(uint8_t sp, int r, int c) {
  if (sp <= SP_DRAGON || sp == SP_SHARK) return 99;
  static uint8_t tab[FISH_H][FISH_W], of = 0;             // 最多一條限定魚，換種類才重算
  if (of != sp) { of = sp; const char *const *S = fishSprite(sp); for (int y = 0; y < FISH_H; y++) for (int x = 0; x < FISH_W; x++) tab[y][x] = limThickCalc(sp, y, x, S[y][x]); }
  return tab[r][c];
}

// 骷髏魚的骨頭：從尾巴開始一節一節飄開，在水裡輕輕浮著，再從頭開始一節一節接回來。gr 0 = 尾巴，6 = 頭
static void bonePos(int gr, float a, float &dx, float &dy) {
  auto k = [](float q) { q = constrain(q, 0.0f, 1.0f); return q * q * q * (q * (q * 6 - 15) + 10); };
  static const int8_t UP[7] = {-5, 6, -6, 5, -7, 6, -3};
  const float o = k((a - gr * 0.028f) / 0.30f) * (1 - k((a - 0.56f - (6 - gr) * 0.022f) / 0.30f));
  dx = (gr - 3) * 5.0f * o; dy = (UP[gr] + 1.8f * fastSin(a * 13.0f + gr * 1.1f)) * o;
}
// 賽龍舟：先退後、跟著鼓點越划越快、衝出去、再慢慢滑回原位
static float raceDx(float a) { auto k = [](float q) { q = constrain(q, 0.0f, 1.0f); return q * q * (3 - 2 * q); }; return -16 * k(a / 0.12f) + 50 * k((a - 0.50f) / 0.18f) - 34 * k((a - 0.84f) / 0.15f); }
static float raceBeat(float a) { float q = constrain((a - 0.10f) / 0.40f, 0.0f, 1.0f); return q * 1.5f + q * q * 3.5f + constrain((a - 0.50f) / 0.20f, 0.0f, 1.0f) * 4; }
// 把動作疊到要畫的那一份上，魚本身的位置不變
static void poseLimited(Fish &g) {
  float a = limNow->a, e = fastSin(a * 3.14159265f), d = limNow->dir;
  auto spin = [&](int turns) {
    auto face = [&](float q) { q = q * q * (3 - 2 * q) * 6.2831853f * turns; return asinf(constrain(cosf(q), -1.0f, 1.0f)) / 1.5707963f * d; };
    g.turnScale = face(a); g.turnBack = false;
    for (int k = 0; k < 8; k++) g.spine[k] = face(max(0.0f, a - k * 0.012f));
  };
  switch (g.species) {
    case SP_SKELETON:   limSplit = a; break;                                                      // 骨頭散開再接回來
    case SP_FORTUNE:    spin(2); g.y -= 8 * e; break;                                                 // 轉圈灑金幣
    case SP_RABBIT:     if (a > 0.22f && a < 0.78f) { float q = fmodf((a - 0.22f) / 0.14f, 1.0f), n = q < 0.35f ? fastSin(q / 0.35f * 3.14159f) : 0.0f; g.x += d * 3 * n; g.pitch += 0.22f * n; if (q > 0.35f) g.y += fastSin(q * 44) * 0.9f; } else if (a >= 0.80f) { float q = fastSin((a - 0.80f) / 0.20f * 3.14159f); g.y -= 12 * q; g.pitch -= 0.3f * q; } break;      // 一口一口咬月餅，嚼一嚼，吃完開心跳一下
    case SP_DRAGONBOAT: { float b = raceBeat(a), q = b - (int)b; g.x += d * raceDx(a); if (a > 0.10f && a < 0.50f) { g.x += d * 4 * fastSin(q * 3.14159f); g.pitch += 0.12f * fastSin(q * 6.28319f); } else if (a > 0.74f) { float w = min(1.0f, (1.0f - a) * 8); g.pitch += 0.28f * fastSin((a - 0.74f) * 62) * w; g.y -= 5 * fabsf(fastSin((a - 0.74f) * 31)) * w; } } break;   // 跟著鼓點划，衝刺，搶到旗子甩一甩
    case SP_EGGFISH:    { float o = constrain((a - 0.16f) / 0.12f, 0.0f, 1.0f), c = constrain((a - 0.84f) / 0.08f, 0.0f, 1.0f); limLid = o * o * (3 - 2 * o) * (1 - c * c); limLidA = a; g.pitch = 0; if (a < 0.16f) g.x += fastSin(a * 150) * 1.6f; else if (a > 0.92f) g.y += 3 * fastSin((a - 0.92f) * 39.27f); } break;      // 抖一抖，把自己打開，再蓋回去
    case SP_SKYLAMP:    { float w = min(1.0f, min(a, 1 - a) * 7); w = w * w * (3 - 2 * w); limStill = w; g.y -= 14 * e; g.x += 3 * w * fastSin(a * 9.0f); g.pitch = 0; } break;                                             // 許願：輕輕浮起來，看著「福」字和小天燈升空
    case SP_KOI:        if (a < 0.30f) g.pitch += 0.16f * fastSin(a * 95) * min(1.0f, a * 12); else if (a > 0.55f) g.y -= 5 * fabsf(fastSin((a - 0.55f) * 20.944f)); break;   // 跟著籤筒搖，抽到大吉開心地跳
    case SP_FIREFLY:    g.y -= 14 * e; break;                                                         // 發大光，螢火蟲圍過來
    case SP_MAPLE:      spin(2); break;                                                               // 捲起一陣落葉
    case SP_SNOW:       if (a < 0.50f) g.y += 5 * min(1.0f, a * 6) + fastSin(a * 60) * 1.2f; else if (a < 0.62f) { float q = fastSin((a - 0.50f) / 0.12f * 3.14159f); g.y -= 13 * q; g.x += d * 7 * q; g.pitch -= 0.5f * q; } break;      // 頂著越滾越大的雪球，再用頭頂出去
    case SP_NIAN:       if (a < 0.30f) { float q = fastSin(a / 0.30f * 1.5708f); g.x -= d * 8 * q; g.pitch += 0.25f * q; } else { float q = min(1.0f, (a - 0.30f) * 14), o = min(1.0f, (1.0f - a) * 5); g.x += d * (-8 + 18 * q) * o; g.pitch += (0.25f - 0.60f * q) * o; if (a < 0.75f) { g.x += fastSin(a * 160) * 1.5f; g.y += fastSin(a * 130) * 1.2f; } } break;      // 先縮身蓄力，再往前大吼
    case SP_SANTA:      g.y -= 26 * e; g.pitch -= 0.35f * fastCos(a * 3.14159f) * min(1.0f, e * 4); break;              // 跳起來撒禮物
    case SP_ICE:        g.pitch -= 0.22f * e; g.x -= d * 5 * e; break;                                 // 吸一口氣，往前吐出寒氣
  }
  g.y = max(g.y, WATER_SURFACE_Y + 16.0f);
  g.x = constrain(g.x, (float)(VIEW_X0 + 12), (float)(VIEW_X1 - 12));
}

// 被冰住的魚：外面一塊透明的冰，快解凍時出現裂痕
static void drawIceBlock(const Fish &f, float left) {
  float s = getFishScale(f), in = min(1.0f, (ICE_HOLD_SEC - left) * 4); int w = (int)(30 * s * in), h = (int)(20 * s * in), cx = (int)f.x + (left < 0.8f ? (((int)(left * 30) & 1) ? 1 : -1) : 0), cy = (int)f.y;
  if (w < 3) return;
  const uint16_t ice = canvas.color565(110, 205, 255), rimC = canvas.color565(190, 240, 255), hi = canvas.color565(255, 255, 255);
  for (int y = max(-h, VIEW_Y0 - cy); y <= min(h, VIEW_Y1 - cy); y++) {
    int cut = max(0, abs(y) - (h - 5)), ww = w - cut; uint16_t *row = canvasBuf + (cy + y) * SCREEN_W + cx;
    for (int x = max(-ww, VIEW_X0 - cx); x <= min(ww, VIEW_X1 - cx); x++) {
      bool edge = abs(y) == h || abs(x) >= ww - (cut ? 1 : 0); int g = x + y + 200;
      row[x] = edge ? swap565(rimC) : swap565(mix565(swap565(row[x]), (g % 23 < 3 && y < h / 3) ? hi : ice, (g % 23 < 3 && y < h / 3) ? 15 : 12));
    }
  }
  cvHLine(cx - w + 5, cy - h + 3, w / 2, hi); cvVLine(cx - w + 3, cy - h + 5, h / 2, hi);
  if (left < 1.1f) { int n = 2 + (int)((1.1f - left) * 5); int px = cx - w / 3, py = cy - h; for (int k = 1; k <= min(n, 7); k++) { int x = cx - w / 3 + ((k & 1) ? 7 : -3) + k * 2, y = cy - h + k * h * 2 / 7; cvLine(px, py, x, y, hi); if (k == 3) cvLine(x, y, x + w / 2, y - 5, hi); if (k == 5) cvLine(x, y, x - w / 2, y + 3, hi); px = x; py = y; } }
}

// ================= 限定魚的告別：每種一小段劇情，畫面只看「告別到第幾秒」 =================
static const char *const ART_REAPER[22] = {"......2222......", ".....21111222...", "....2111111112..", "....2133333112..", "....2134343112..", "....2133333112..", "....2113131112..", ".....21111112...", "....2111111112..", "...211111111112.", "..21111111111112", "..21111211121112", "..21111211121112", "..21111211121112", "..21111211121112", "...2111211121112", "...211121112112.", "..2111211112112.", "..211211111212..", "..21.211.2112...", "..1...11...1....", ".......1........"};
static const char *const ART_CHANGE[85] = {"..................................>>777>>..................................", "................................>>7777777>>................................", "...............................>@771111177@>...............................", "..............................>>@11@@@@111@>>..............................", "..............................>@@1@@@@@@11@@>..............................", "..............................>@@1@@19111@@@>..............................", "..............................>>@1@@@311@@@>>..............................", "..............................>>>@@99999@@>>>..............................", ".............................>>1199996999911>>.............................", "............................>1119997>>>7999111>............................", "...........................3>111977@@>@@779111>3...........................", "..........................6661777@@@@>@@@@7771666..........................", ".........................369637@@@@11111@@@@736963.........................", "..........................66677@@111161111@@77666..........................", "..........................>377@@11122622111@@773>..........................", "..........................>11@@1112222222111@@11>..........................", "..........................>11@111@@22222@@111@11>..........................", "..........................>1@@112222222222211@@1>..........................", "..........................>1@11122222222222111@1>..........................", "..........................>11112>>>>222>>>>21111>..........................", "..........................>11@@@2>3222223>2@@@11>..........................", "..........................>1>@772>>22222>>277@>1>..........................", "..........................>1>@772552222255277@>1>..........................", "..........................>1>@7@88222822288>7@>1>..........................", "...........................>>@7>22222222222>7@>>...........................", "...........................>>@7>.2226662222>7@@>...........................", "............................@@79.222222222.97@@............................", "............................@@79..2222222..97@@............................", "............................>@73...22222...37@>............................", "............................>@79...88888...97@>............................", ".............................@77>..88888...77@.............................", ".............................>@7>...282...>7@>.............................", "..............................@7@...222.4.@7@..............................", "..............................@7@244222442@7@..............................", "..............................@@@224222422@@@..............................", "..............................@@>222222222>@@>.............................", ".............................>@@>992232299>@@>.............................", ".............................>@@>9999999995@@>.............................", ".............................@@@54455555544@@@.............................", ".............................@@@54444444445@@@.............................", ".............................>>>55555555555>>>.............................", "................................99999999999................................", "................................99999399999................................", ".................................59999999555...............................", "................................5999999999::5..............................", "................................59999999995:5..............................", "...............................55:959999955::..............................", "...............................5::559999554::5.............................", "...............................5:55599995545:5.............................", "..............................5::65:9559:644::.............................", "..............................5::65:95=9:644::.............................", "..............................5:66<:95=996545:5............................", ".............................5::65<995=996544::............................", ".............................5:665<995=996644::............................", "............................5::66<<995=<:66545:5...........................", "............................5::65<<99==<:66544::...........................", "...........................5::665<<9;==<::6544::...........................", "...........................5:666<<::5==5::66545:5..........................", "..........................5::665<<:;5==5<:66544::..........................", ".........................5::6665<<:;5==5<:665445:5.........................", ".........................5:5665<<<:;5==5<:666445::.........................", "........................5::6665<<:;;5==5<::66544::.........................", "........................::66665<<:;;5===<::665445:5........................", ".......................::56665<<::;;5===<<:665444::........................", "......................::566665<<:;;;5==5<<:6654445:........................", "......................::66665<<::;;55===<<:6665445::.......................", ".....................::566665<<:<;;5====<<5:665445::.......................", "....................::566665<<::5;;5====<<5:6654445:.......................", "...................::5666655<<:<;;;5====<<<:6654445::......................", "...................:5666665<<::<;;;5====<<<::655445::......................", "..................::666665<<<:<5;;;5====<<<5:665444::......................", ".................::6666655<<::<;;;55====<<<5:6654445:......................", "................::6666655<<<<<5;;;5=====<<<566654445:......................", "................::666655<<<<<<5;;;5=====<<<566655444::.....................", "...............::6666655<<<<<55;;;5=====<<<566665444::.....................", "...............66666655<<<<<<5;;;;5=====<<<566665444::.....................", "...............6666655<<<<<<55;;;;5=====<<<556665444::.....................", "...............5666555<<<<<<55;;;55====5<<<<5666554445.....................", ".................5555<<<<<<55;;;;5=====5<<<<566655444......................", "..................5555<<<<<55;;;;5=====5<<<<566665555......................", ".....................5<<<<555;;;;5=====5<<<<56666555.......................", ".......................555555;;;55=====5<<<<5666655........................", "...........................55;;;55=====5<<<<566665.........................", "................................55=====5<<<<5555...........................", "...................................===555<<<55............................."};
static const char *const ART_CHAIR[54] = {"...........................................................................", "...........................................................................", "...........................................................................", "...........................................................................", "...........................................................................", "...........................................................................", "...........................................................................", "...........................................................................", "...........................................................................", "...........................................................................", "...........................................................................", "...........................................................................", "...........................................................................", "...........................................................................", ".............................>>>>..........................................", "............................>1111>.........................................", "...........................>11111>.........................................", "..........................>11>>>1>.........................................", ".........................>1@>@@@>>.........................................", "........................>1@>@@@@@>.........................................", ".......................>1@@>@@@@@@.........................................", "......................>1@@>@@@@@@@.........................................", "....................>>1@@@>@77>>@>.........................................", "..................>>11@@@>@7>>11>>.........................................", ".............>>>>>11@@@11>@>11111>.........................................", "...........>>111@@@@@@11>@7>111111>........................................", "........>>1@@@@@@@@1111>>@71111111>........................................", "......>>@@@@11111111>>.>@7>1@@1111>........................................", "....>>@@@1111>>>>>>...>@77>1@@111>.........................................", "..>>@@@11>>>.........>@77@1@@>>>>>.........................................", ">>1@@11>............>@77@>1@>@@@>>.........................................", "1111>>............>>777@@>1@>@@@@>.........................................", ">1>>...........>>@777@@@>1@@@@@@@>.........................................", ".............>>7777@@@@@>1@>@@@@@..........................................", "...........>@7777@@@@@@>1@@>@@@@>..........................................", "........>>7777@@@@@@>>.>@@@>7@@@>..........................................", ".....>>7777@@@@@>>>...>@@77@7@@@...........................................", "..>>@@77@@@@@>>......>@@77>@7@@>...........................................", ".>@@@@@@@>>>.......>>@@771>77@@>...........................................", ".>@@@>>>..........>@@77111@7@@>............................................", "..>>............>@@@77111>77@@>............................................", "..............>@@@777111>@7@@>.............................................", "............>@@@@17111>.>77@@>.............................................", ".........>>@@@111111>>.>77@@>..............................................", ".......>@@@@11111>>...>77@@>...............................................", "....>>1@@11111>>>....777@@>................................................", "...11111111>>>.....>77@@@>.................................................", "..>11111>>........777@@@>..................................................", "...>>>>.........>@7@@@>>...................................................", ".............>>@@@@@@>.....................................................", "..........>>@@@@@@@>>......................................................", ".........>@@@@@@>>.........................................................", ".........>@@>>>............................................................", "..........>................................................................"};
static const char *const ART_DEER[11] = {".........3.3.3..", "..........333...", "...........11...", "..........11611.", "5........1111114", ".111111111112...", ".11111111112....", ".1122221111.....", ".11.....11......", ".1.1...1.1......", "5...5.5...5....."};
static const char *const ART_SLEIGH[11] = {"11......................", "111..................2..", "1111................1.2.", "11111..............11.2.", "1111111..........1111.2.", ".1122222222222222211.2..", ".1111111111111111111....", "..11111111111111111.....", "....2....2.....2........", "..2222222222222222222.2.", ".....................22."};
static const char *const ART_BOAT[6] = {"...4..4..4...33.", "...5..5..5..3363", "2..5..5..5.13333", ".2111111111113..", "..22222222222...", "...3..3..3......"};
static const char *const ART_DRUM[8] = {"..333333333..", ".34444444443.", "3444444444443", ".33333333333.", "1131111111311", "1111111111111", "1131111111311", ".11111111111."};
static const char *const ART_LEAF[17] = {"........2........", ".......222.......", ".......232.......", "....2.22322.2....", "....222232222....", "2....2223222....2", "222..2223222..222", ".223222232222322.", ".222322232223222.", "..2223223223222..", "..2222323232222..", ".222222333222222.", "...22222322222...", ".....2223222.....", "........4........", "........4........", "........4........"};

static float farewellLen(uint8_t sp) {                         // 每段幾秒
  switch (sp) {
    case SP_SKELETON: return 8.0f; case SP_FORTUNE: return 7.0f; case SP_NIAN: return 6.0f; case SP_RABBIT: return 11.8f; case SP_DRAGONBOAT: return 7.0f; case SP_EGGFISH: return 7.8f;
    case SP_SKYLAMP: return 7.5f; case SP_SANTA: return 8.0f; case SP_ICE: return 8.6f; case SP_SNOW: return 13.8f; default: return 7.5f;
  }
}
// 半透明的一塊：a 是 0～32，後面的東西會透出來
static void fadeBox(int x, int y, int w, int h, uint16_t c, int a) {
  if (a >= 32) { cvFillRect(x, y, w, h, c); return; }
  if (gildAmt) c = gildCol(c);
  const int xa = max(x, VIEW_X0), xb = min(x + w - 1, VIEW_X1), ya = max(y, VIEW_Y0), yb = min(y + h - 1, VIEW_Y1);
  for (int j = ya; j <= yb; j++) { uint16_t *p = canvasBuf + j * SCREEN_W; for (int i = xa; i <= xb; i++) p[i] = swap565(mix565(swap565(p[i]), c, a)); }
}
static void drawArt(const char *const *A, int n, float cx, float cy, int px, bool flip, const RGB *pal, int np, float m) {
  const int al = (int)(constrain(m, 0.0f, 1.0f) * 32.0f + 0.5f); if (al <= 0) return;
  int w = strlen(A[0]), x0 = (int)cx - w * px / 2, y0 = (int)cy - n * px / 2; uint16_t col[16]; for (int i = 0; i < np; i++) col[i] = canvas.color565(pal[i].r, pal[i].g, pal[i].b);
  for (int r = 0; r < n; r++) for (int c = 0; c < w;) {
    char ch = A[r][flip ? w - 1 - c : c]; int e = c + 1; while (e < w && A[r][flip ? w - 1 - e : e] == ch) e++;
    if (ch != '.') fadeBox(x0 + c * px, y0 + r * px, (e - c) * px, px, col[ch - '1'], al);
    c = e;
  }
}
// 死神的鐮刀（造型參考 Growtopia 的 Apocalypse Scythe）：深色長柄、發光的綠色大彎刃、尾端一根尖刺；th 是轉多少，in 是淡入
static void drawScythe(float hx, float hy, float th, float d, float in) {
  const int al = (int)(constrain(in, 0.0f, 1.0f) * 32.0f + 0.5f);
  const float sn = fastSin(th), cs = fastCos(th); const int ax = (int)(d * cs * 256), ay = (int)(-sn * 256), bx = (int)(-d * sn * 256), by = (int)(-cs * 256), ox = (int)hx, oy = (int)hy;
  static const RGB G[9] = {{38, 56, 66}, {104, 136, 146}, {10, 92, 62}, {22, 160, 96}, {52, 222, 134}, {168, 255, 208}, {232, 255, 242}, {20, 34, 42}, {80, 255, 160}}; uint16_t c[9]; for (int k = 0; k < 9; k++) c[k] = canvas.color565(G[k].r, G[k].g, G[k].b);
  for (int wy = -44; wy <= 44; wy++) for (int wx = -44; wx <= 44; wx++) {
    const int X = wx * ax + wy * ay, Y = wx * bx + wy * by, x = (X + 128) >> 8, y = (Y + 128) >> 8; int k = -1;      // x 負的是刀刃那邊，y 往上是刀頭
    if (y < -25 || y > 40 || x < -30 || x > 11) continue;
    if (y >= -18 && y <= 36 && x >= -1 && x <= 1) k = x == 0 ? 1 : (y & 7) == 0 ? 7 : 0;                              // 長柄
    else if (y < -18) { if (abs(x) * 3 <= y + 25) k = x ? 4 : 5; }                                                     // 尾端尖刺
    if (y >= 27 && y <= 39 && abs(x) + abs(y - 33) <= 5) k = abs(x) + abs(y - 33) <= 1 ? 6 : abs(x) + abs(y - 33) <= 3 ? 7 : 1;      // 接頭的飾紋
    else if (x < 0) { const int o = (x + 2) * (x + 2) + (y - 21) * (y - 21), n = (x - 1) * (x - 1) + (y - 17) * (y - 17); if (o <= 16 * 16 && n >= 210) k = o > 15 * 15 ? 2 : n < 245 ? 5 : n < 300 ? 4 : 3; }      // 彎刃
    else if (x > 1 && y > 26) { const int o = (x - 1) * (x - 1) + (y - 26) * (y - 26), n = (x - 1) * (x - 1) + (y - 24) * (y - 24); if (o <= 49 && n >= 49) k = o > 34 ? 4 : 3; }      // 背後的小勾
    if (k >= 0) { if (al >= 32) giPixel(ox + wx, oy + wy, c[k]); else fadeBox(ox + wx, oy + wy, 1, 1, c[k], al); }
  }
}
// 嫦娥：臉和上身不動，後面的長髮和裙襬像在水裡一樣飄，越到末端擺得越大
static void drawChange(float cx, float cy, bool flip, const RGB *pal, float t, float z) {
  const int W = 75, N = 85, HN = 54, HX = 34, WA = 47, x0 = (int)cx - W / 2, y0 = (int)cy - N / 2; uint16_t col[16]; for (int i = 0; i < 16; i++) col[i] = canvas.color565(pal[i].r, pal[i].g, pal[i].b);
  auto X = [&](int c) { return x0 + (flip ? W - 1 - c : c); };
  if (z < 0.98f) {                                                // 越飛越遠：整個縮小（這時看不出飄動，頭髮簡單擺一下）
    const int pw = (int)(W * z / 2), ph = (int)(N * z / 2) + 2; int8_t cc[W + 2], hd[W + 2];
    for (int px = -pw; px <= pw; px++) { const int c = (int)((flip ? -px : px) / z + W / 2), k = px + pw; cc[k] = c < 0 || c >= W ? -1 : c; if (cc[k] >= 0 && c <= HX) { const float u = (float)(HX - c) / HX; hd[k] = (int8_t)(int)(u * 6.0f * fastSin(t * 2.5f - u * 4.2f)); } }
    for (int py = -ph; py <= ph; py++) {
      const float fy = py / z + N / 2, v = max(0.0f, (fy - WA) / (N - WA)); const int r = (int)fy, off = (int)(v * v * 6.5f * fastSin(t * 2.0f - v * 2.8f));
      for (int k = 0; k <= pw * 2; k++) {
        const int c = cc[k]; if (c < 0) continue; char ch = '.'; const int bc = c - off; if (r >= 0 && r < N && bc >= 0 && bc < W) ch = ART_CHANGE[r][bc];
        if (ch == '.' && c <= HX) { const int hr = r - hd[k]; if (hr >= 0 && hr < HN) ch = ART_CHAIR[hr][c]; }
        if (ch != '.') giPixel((int)cx + k - pw, (int)cy + py, col[ch - '1']);
      }
    }
    return;
  }
  for (int c = 0; c <= HX; c++) {                                 // 長髮：一波一波往髮尾傳
    float u = (float)(HX - c) / HX; int dy = (int)floorf(u * (6.0f * fastSin(t * 2.5f - u * 4.2f) + 2.0f * fastSin(t * 4.3f - u * 8.0f)) + 0.5f);
    for (int r = 0; r < HN; r++) { char ch = ART_CHAIR[r][c]; if (ch != '.') giPixel(X(c), y0 + r + dy, col[ch - '1']); }
  }
  for (int r = 0; r < WA; r++) for (int c = 0; c < W;) { char ch = ART_CHANGE[r][c]; int e = c + 1; while (e < W && ART_CHANGE[r][e] == ch) e++; if (ch != '.') cvFillRect(flip ? X(e - 1) : X(c), y0 + r, e - c, 1, col[ch - '1']); c = e; }
  int8_t hem[W + 20]; for (int c = -10; c < W + 10; c++) hem[c + 10] = (int8_t)floorf(16 * (1.8f * fastSin(t * 3.1f - c * 0.24f) + 0.8f * fastSin(t * 2.0f + c * 0.13f)));
  for (int r = WA; r < N + 3; r++) {                              // 裙子：左右擺，裙襬還會起伏
    float v = (float)(r - WA) / (N - WA); int sx = (int)floorf(v * v * 6.5f * fastSin(t * 2.0f - v * 2.8f) + v * 1.6f * fastSin(t * 3.4f - v * 5.0f) + 0.5f), vi = (int)(v * 16);
    for (int c = -10; c < W + 10; c++) { int sc = c - sx, sr = r - ((hem[c + 10] * vi + 128) >> 8); if (sc < 0 || sc >= W || sr < WA || sr >= N) continue; char ch = ART_CHANGE[sr][sc]; if (ch != '.') giPixel(X(c), y0 + r, col[ch - '1']); }
  }
}
// 嫦娥的一隻手和薄紗袖子：j 是左邊還右邊；hug 0 是張開，1 是抱著。front 那隻從兔子前面的下方抱住，另一隻在兔子後面托著
static void drawChangeArm(float cx, float cy, const RGB *P, float t, float hug, float z, int j, bool front) {
  auto C = [&](int k) { return canvas.color565(P[k - 1].r, P[k - 1].g, P[k - 1].b); };
  const float sw = 1.3f * fastSin(t * 2.2f + j), ax = 9, ay = -5, bx = 15 + (front ? 4 : 3) * hug, by = (front ? 12 : 6) * hug + sw * 0.5f, ex = 20 - (front ? 19 : 5) * hug, ey = 6 + (front ? 13 : 9) * hug + sw * (1 - hug);
  auto at = [&](float e, float &x, float &y) { float n = 1 - e; x = cx + z * j * (n * n * ax + 2 * n * e * bx + e * e * ex); y = cy + z * (n * n * ay + 2 * n * e * by + e * e * ey); };
  float x, y;
  for (int o = 1; o >= 0; o--) for (int k = 0; k <= 14; k++) { float e = k / 14.0f; at(e, x, y); float w = (2.3f + 1.9f * e) * z + o; fillDisc((int)x, (int)(y + e * z), (int)w, (int)w, o ? C(11) : C(k > 12 ? 4 : 3)); }
  for (int k = 3; k <= 11; k++) { at(k / 14.0f, x, y); cvFillRect((int)x, (int)(y + z), z > 0.6f ? 2 : 1, z > 0.6f ? 2 : 1, C(6)); }
  for (int k = 0; k <= 5; k++) { at(1.0f + k * 0.055f, x, y); int r = z > 0.6f ? 1 : 0; fillDisc((int)x, (int)(y + z), r, r, C(2)); }
}
// 月亮上的影子：嫦娥抱著兔子（x、y 是離中心多遠，照原本大小算）
static bool changeShadow(float x, float y, bool flip) {
  const float d = flip ? -1 : 1; float rx = x * -d, a;             // 兔子頭朝的方向
  a = (rx - 9) / 20; float b = (y - 11) / 8; if (a * a + b * b < 1) return true;
  a = (rx + 16) / 5; b = (y - 8) / 5; if (a * a + b * b < 1) return true;
  for (int k = 0; k < 2; k++) { float ex = rx - 16 + k * 6, ey = y + 2, q = ex + ey * -0.55f; a = q / 2.6f; b = ey / 9; if (a * a + b * b < 1) return true; }
  int c = (int)((flip ? -x : x) + 37.5f), r = (int)(y + 42.5f); if (c < 0 || c >= 75 || r < 0) return false;
  return (r < 85 && ART_CHANGE[r][c] != '.') || (r < (int)(sizeof(ART_CHAIR) / sizeof(ART_CHAIR[0])) && ART_CHAIR[r][c] != '.');
}
// 祥雲
static void drawAuspicious(int x, int y, float k, float t) {
  if (k <= 0.05f) return;
  static const int8_t P[7][3] = {{-26, 3, 7}, {-15, -1, 9}, {-2, -3, 11}, {12, -1, 9}, {24, 3, 7}, {-8, 5, 8}, {8, 5, 8}};
  uint16_t gold = canvas.color565(236, 176, 84), lite = canvas.color565(255, 246, 222), line = canvas.color565(214, 146, 60);
  for (int pass = 0; pass < 2; pass++) for (int i = 0; i < 7; i++) { int r = (int)((P[i][2] + fastSin(t * 2 + i) * 0.8f) * k); if (r > 0) fillDisc(x + (int)(P[i][0] * k), y + (int)(P[i][1] * k) + (pass ? 0 : 3), r, r, pass ? lite : gold); }
  if (k > 0.8f) for (int i = 0; i < 3; i++) for (int q = 0; q < 14; q++) { float a = q * 0.42f, r = 5.5f - q * 0.36f; giPixel(x - 16 + i * 16 + (int)(fastCos(a) * r), y + 2 + (int)(fastSin(a) * r), line); }
}
static void drawButterfly(int x, int y, int k, float t) {
  static const RGB C[5] = {{255, 130, 180}, {255, 214, 80}, {120, 215, 140}, {120, 185, 255}, {206, 150, 255}}; const RGB &c = C[k % 5];
  int w = 2 + (int)(fabsf(fastSin(t * 11 + k)) * 4); uint16_t a = canvas.color565(c.r, c.g, c.b), b = limCol(c.r, c.g, c.b, 0.65f);
  cvFillRect(x - w, y - 4, w, 5, a); cvFillRect(x + 1, y - 4, w, 5, a); cvFillRect(x - w + 1, y + 1, w - 1, 3, b); cvFillRect(x + 1, y + 1, w - 1, 3, b); cvVLine(x, y - 3, 7, canvas.color565(96, 70, 60)); giPixel(x - 1, y - 5, a); giPixel(x + 1, y - 5, a);
}
// 大楓葉，可以轉動
static void drawBigLeaf(float cx, float cy, float ang, float size) {
  if (size < 0.2f) return;
  static const RGB C[3] = {{236, 72, 30}, {255, 196, 84}, {150, 74, 30}}; uint16_t col[3]; for (int i = 0; i < 3; i++) col[i] = swap565(canvas.color565(C[i].r, C[i].g, C[i].b));
  int R = (int)(12.5f * size), co = (int)(fastCos(ang) * 256 / size), si = (int)(fastSin(ang) * 256 / size), ix = (int)cx, iy = (int)cy;
  for (int y = max(-R, VIEW_Y0 - iy); y <= min(R, VIEW_Y1 - iy); y++) for (int x = max(-R, VIEW_X0 - ix); x <= min(R, VIEW_X1 - ix); x++) {
    int u = (x * co + y * si + 2176) >> 8, v = (y * co - x * si + 2176) >> 8;
    if (u >= 0 && u < 17 && v >= 0 && v < 17 && ART_LEAF[v][u] != '.') canvasBuf[(iy + y) * SCREEN_W + ix + x] = col[ART_LEAF[v][u] - '2'];
  }
}
// 畫告別中的魚。hide：0 = 整條、1 = 超過 x = v 那條線的部分看不見（鑽進去）、2 = 一點一點消失，v = 0～1
static inline int farewellNoise(uint32_t a, uint32_t b) { uint32_t h = a * 73856093u ^ b * 19349663u; h ^= h >> 13; h *= 1274126177u; h ^= h >> 16; return h & 255; }
static void farewellFish(const Fish &f, float t, float x, float y, float pitch, float turn, float grown, int hide, float v) {
  if (fabsf(turn) == 1.0f && turn * f.turnScale < 0.99f && f.dyingProgress < 0.2f) turn = f.turnScale;      // 還在轉身
  Fish g = f; g.dying = g.corpse = g.sleeping = false; g.x = x; g.y = y; g.pitch = pitch; g.turnBack = f.turnBack && turn == f.turnScale; g.turnScale = turn; { float q = min(1.0f, f.dyingProgress * farewellLen(f.species) / 1.3f); q = q * q * (3 - 2 * q); g.age = g.maxAge * grown * (1.0f - 0.4f * q); }      // 老了泛白的顏色慢慢變回鮮豔，不會一下子變色
  g.effort = 0.7f; for (auto &q : g.spine) q = turn;
  int x0 = max(VIEW_X0, (int)x - 42), y0 = max(VIEW_Y0, (int)y - 34), w = min(VIEW_X1, (int)x + 42) - x0 + 1, h = min(VIEW_Y1, (int)y + 34) - y0 + 1;
  if (w <= 0 || h <= 0 || (hide == 2 && v >= 1)) return;
  uint16_t *keep = hide ? (uint16_t *)malloc(w * h * 2) : nullptr;
  if (keep) for (int r = 0; r < h; r++) memcpy(keep + r * w, canvasBuf + (y0 + r) * SCREEN_W + x0, w * 2);
  byeK = byeGlow(&f - fishes, t); drawUnifiedPixelFish(g, t); byeK = 0.0f;
  if (keep) {
    float d = (hide == 1 ? f.targetVx : f.turnScale) >= 0 ? 1.0f : -1.0f; int lim = (int)(v * 256), ix = (int)x, iy = (int)y;
    if (hide == 1) {                                      // 過了裂縫的那一邊整段換回背景
      const int cut = d > 0 ? (int)floorf(v) + 1 - x0 : (int)ceilf(v) - x0, a = d > 0 ? constrain(cut, 0, w) : 0, b = d > 0 ? w : constrain(cut, 0, w);
      if (b > a) for (int r = 0; r < h; r++) memcpy(canvasBuf + (y0 + r) * SCREEN_W + x0 + a, keep + r * w + a, (b - a) * 2);
    } else for (int r = 0; r < h; r++) for (int c = 0; c < w; c++) {
      bool gone = farewellNoise((x0 + c - ix + 64) >> 1, (y0 + r - iy + 64) >> 1) < lim;
      if (gone) canvasBuf[(y0 + r) * SCREEN_W + x0 + c] = keep[r * w + c];
    }
    free(keep);
  }
}
// 每種告別要多大的空間：前面、後面、最高、最低
static void farewellRoom(uint8_t sp, int &a, int &b, int &lo, int &hi) {
  a = b = 40; lo = VIEW_Y0 + 56; hi = VIEW_Y1 - 62;
  switch (sp) {
    case SP_SKELETON: a = 96; b = 30; break; case SP_RABBIT: a = 86; b = 30; lo = VIEW_Y0 + 72; hi = VIEW_Y1 - 74; break; case SP_DRAGONBOAT: a = 98; b = 34; lo = VIEW_Y0 + 62; hi = VIEW_Y1 - 78; break;
    case SP_KOI: a = 104; b = 30; lo = VIEW_Y0 + 70; hi = VIEW_Y1 - 74; break; case SP_SANTA: a = 76; b = 56; hi = VIEW_Y1 - 72; break; case SP_NIAN: a = b = 48; lo = VIEW_Y0 + 62; break;
    case SP_SNOW: a = b = 44; hi = VIEW_Y1 - 104; break;
    case SP_ICE: a = b = 54; lo = VIEW_Y0 + 62; hi = VIEW_Y1 - 66; break;
  }
}
uint32_t farewellGo = 0;                                          // 主人餵過、準備離開的限定魚
void startFarewell(Fish &f) {
  int a, b, lo, hi; farewellRoom(f.species, a, b, lo, hi); float d = f.turnScale >= 0 ? 1.0f : -1.0f, ahead = d > 0 ? VIEW_X1 - f.x : f.x - VIEW_X0;
  if (ahead < a && VIEW_X1 - VIEW_X0 - ahead > ahead) d = -d;       // 前面太窄就先轉身
  f.targetVx = d * 0.3f; f.dying = true; f.sleeping = false; f.dyingProgress = 0.0f;
}
// 點餵食時：有在等告別的限定魚或龍，一次送一條離開
bool feedFarewell() {
  for (auto &f : fishes) if (f.active && f.dying && (isLimitedSpecies(f.species) || f.species == SP_DRAGON)) return false;
  if (farewellGo || dragonFarewellDelay >= 0.0f) return false;
  for (int i = 0; i < MAX_FISH; i++) { Fish &f = fishes[i]; if (f.active && !f.dying && !f.corpse && isLimitedSpecies(f.species) && i != limLeave && iceHold[i] <= 0.0f && f.age >= f.maxAge) { f.sleeping = false; spawnHeart(f.x, f.y - 16); unfedT[i] = 0.0f; farewellGo = 1UL << i; return true; } }
  for (int i = 0; i < MAX_FISH; i++) { Fish &f = fishes[i]; if (f.active && !f.dying && !f.corpse && f.species == SP_DRAGON && f.age >= f.maxAge) { f.sleeping = false; spawnHeart(f.x, f.y - 16); unfedT[i] = 0.0f; dragonFarewellDelay = 0.3f; return true; } }
  return false;
}
// 限定魚蛋的特效：每種不一樣，繞到後面的會被蛋擋住（front 分前後兩次畫）
void drawLimEggFx(const Egg &e, int ex, int ey, float t, bool front) {
  const float T = t * 0.1591549f; auto P = [&](float n, float k) { float q = T * n + k; return q - floorf(q); };
  auto orb = [&](float a, float rx, float ry, int &x, int &y) { float v = fastSin(a); x = ex + (int)floorf(fastCos(a) * rx + 0.5f); y = ey + (int)floorf(v * ry + 0.5f); return (v > 0) == front; };
  auto star = [&](int x, int y, float m, int r, int g, int b) { if (m < 0.08f) return; uint16_t c = limCol(r, g, b, m); int k = m > 0.6f ? 2 : 1; cvHLine(x - k, y, k * 2 + 1, c); cvVLine(x, y - k, k * 2 + 1, c); };
  int x, y;
  switch (e.species) {
    case SP_SKELETON:                                              // 綠色的霧貼著底下繞，偶爾飄起一縷鬼火
      for (int k = 0; k < 7; k++) if (orb(t + k * 0.8976f, 13, 4, x, y)) { float m = 0.45f + 0.3f * fastSin(t * 2 + k * 2); y += 5; cvFillRect(x - 4, y, 9, 1, limCol(40, 190, 90, m * 0.6f)); cvFillRect(x - 2, y - 1, 6, 1, limCol(90, 255, 140, m)); cvFillRect(x - 3, y + 1, 5, 1, limCol(24, 120, 60, m)); }
      if (front) for (int k = 0; k < 2; k++) { float q = P(3, k * 0.5f), m = fastSin(q * 3.1416f); x = ex + (k ? 11 : -11) + (int)(fastSin(q * 9) * 2); y = ey + 4 - (int)(q * 17); cvFillRect(x - 1, y - 1, 3, 3, limCol(80, 255, 130, m)); giPixel(x, y - 2, limCol(80, 255, 130, m * 0.7f)); giPixel(x, y, limCol(230, 255, 230, m)); }
      break;
    case SP_FORTUNE:                                               // 兩枚金幣繞著轉，灑金光
      for (int k = 0; k < 2; k++) if (orb(t * 2 + k * 3.1416f, 14, 4, x, y)) drawCoin(x, y, t * 3 + k, 1);
      if (front) for (int k = 0; k < 4; k++) star(ex + (k * 13 % 27 - 13), ey - 9 + k * 7 % 15, fastSin(P(4, k * 0.27f) * 3.1416f) - 0.3f, 255, 226, 110);
      break;
    case SP_NIAN:                                                  // 紅紙屑打轉，一個小紅包繞圈
      for (int k = 0; k < 7; k++) if (orb(t * 2 + k * 0.8976f, 12 + k % 3 * 2, 5 + k % 2 * 3, x, y)) cvFillRect(x, y + (int)(fastSin(t * 3 + k) * 2), 1 + ((int)(t * 6 + k) & 1), 2, k % 3 ? canvas.color565(236, 44, 48) : canvas.color565(255, 208, 84));
      if (orb(t + 1.0f, 15, 4, x, y)) { cvFillRect(x - 2, y - 3, 5, 7, canvas.color565(214, 30, 36)); cvFillRect(x - 1, y - 1, 3, 2, canvas.color565(255, 210, 84)); }
      break;
    case SP_RABBIT:                                                // 背後一輪月亮，星星繞著閃
      if (!front) { for (int j = -14; j <= 14; j++) { int h = (int)sqrtf(196.0f - j * j); cvFillRect(ex - h, ey - 2 + j, h * 2 + 1, 1, limCol(255, 236, 164, 0.42f)); } cvFillRect(ex - 10, ey - 9, 4, 3, limCol(255, 236, 164, 0.30f)); cvFillRect(ex + 7, ey + 3, 3, 3, limCol(255, 236, 164, 0.30f)); }
      for (int k = 0; k < 3; k++) if (orb(t + k * 2.0944f, 16, 5, x, y)) star(x, y, 0.82f + 0.18f * fastSin(t * 4 + k * 2), 255, 246, 190);
      break;
    case SP_DRAGONBOAT:                                            // 一圈水波，兩旁濺起水花
      for (int k = 0; k < 14; k++) if (orb(k * 0.4488f, 12 + 2 * fastSin(t * 3 + k), 3, x, y)) cvFillRect(x - 1, y + 7, 3, 1, k & 1 ? canvas.color565(70, 170, 236) : canvas.color565(170, 230, 255));
      if (front) for (int k = 0; k < 6; k++) { float q = P(6, k / 6.0f), d = k & 1 ? 1 : -1; x = ex + (int)(d * (8 + q * 8)); y = ey + 6 - (int)(q * (1 - q) * (36 + k * 5)); cvFillRect(x, y, 2, 2, limCol(150, 224, 255, 1 - q * 0.6f)); }
      break;
    case SP_EGGFISH:                                               // 彩色小點像彩帶繞兩圈
      for (int k = 0; k < 12; k++) if (orb(t * 2 + k * 0.34f, 14, 5, x, y)) { static const RGB C[4] = {{255, 130, 176}, {255, 222, 90}, {120, 210, 255}, {150, 236, 150}}; float m = 1 - k * (front ? 0.03f : 0.07f); cvFillRect(x, y + (int)(fastSin(t + k * 0.34f) * 5), k < 4 ? 3 : 2, k < 4 ? 3 : 2, limCol(C[k & 3].r, C[k & 3].g, C[k & 3].b, m)); }
      break;
    case SP_SKYLAMP:                                               // 暖光一明一暗，小天燈往上飄
      if (!front) for (int k = 0; k < 3; k++) {      // 小天燈先畫，光再補在空的地方，才不會被光的暗邊切掉
        float q = P(2, k / 3.0f); drawMiniLamp(ex + (k - 1) * 13 + (int)(fastSin(q * 6.2832f + k) * 2), ey + 9 - (int)(q * 26), min(1.0f, min(q, 1 - q) * 8)); }
      if (!front) glowDisc(ex, ey, 18, {255, 140, 40}, 0.62f + 0.16f * fastSin(t * 3));
      break;
    case SP_KOI:                                                   // 花瓣繞著打轉
      for (int k = 0; k < 7; k++) if (orb(t + k * 0.8976f, 12 + k % 3 * 2, 6, x, y)) drawPetal(x - 1, y + (int)(fastSin(t * 2 + k * 1.7f) * 3), (int)(t * 3 + k) & 1, 1);
      break;
    case SP_FIREFLY:                                               // 小螢火蟲忽明忽暗
      for (int k = 0; k < 6; k++) if (orb(t * (k & 1 ? 1 : -1) + k * 1.0472f, 11 + k % 3 * 2, 7, x, y)) { float m = 0.35f + 0.65f * max(0.0f, fastSin(t * 3 + k * 2.1f)); if (front && m < 0.5f) continue; y += (int)(fastSin(t * 2 + k) * 3); cvFillRect(x - 1, y - 1, 3, 3, limCol(120, 190, 30, m * 0.6f)); giPixel(x, y, limCol(240, 255, 130, m)); giPixel(x + 1, y, limCol(240, 255, 130, m)); }
      break;
    case SP_MAPLE:                                                 // 小楓葉旋著落下
      for (int k = 0; k < 6; k++) { float q = P(2, k / 6.0f), a = q * 6.2832f + k * 1.3f; if ((fastSin(a) > 0) != front) continue; float m = min(1.0f, min(q, 1 - q) * 6); x = ex + (int)(fastCos(a) * 13); y = ey - 13 + (int)(q * 25); uint16_t c = k % 3 ? limCol(236, 84, 30, m) : limCol(255, 170, 50, m); cvHLine(x - 2, y, 5, c); cvVLine(x, y - 2, 4, c); giPixel(x - 1, y - 1, c); giPixel(x + 1, y - 1, c); giPixel(x, y + 2, limCol(150, 70, 30, m)); }
      break;
    case SP_SNOW:                                                  // 小雪花一直飄
      for (int k = 0; k < 6; k++) { float q = P(2, k / 6.0f); if ((k & 1) != (int)front) continue; drawFlake(ex + (k * 11 % 29 - 14) + (int)(fastSin(q * 6.2832f + k) * 3), ey - 13 + (int)(q * 25), k % 3 ? 1 : 2, min(1.0f, min(q, 1 - q) * 6)); }
      break;
    case SP_ICE:                                                   // 冰晶繞圈，底下冒冷氣
      for (int k = 0; k < 4; k++) if (orb(t + k * 1.5708f, 14, 5, x, y)) { uint16_t c = canvas.color565(170, 236, 255); cvVLine(x, y - 3, 7, c); cvVLine(x - 1, y - 1, 3, c); cvVLine(x + 1, y - 1, 3, canvas.color565(90, 180, 236)); giPixel(x, y - 1, TFT_WHITE); }
      if (front) for (int k = 0; k < 5; k++) { float q = P(2, k * 0.2f), m = fastSin(q * 3.1416f) * 0.75f; if (m > 0.35f) cvFillRect(ex - 11 + k * 5 + (int)(fastSin(q * 6.2832f) * 2), ey + 8 - (int)(q * 5), 5, 1, limCol(190, 236, 255, m)); }
      break;
    case SP_SANTA:                                                 // 紅綠金小燈泡繞一圈，一個小禮物
      for (int k = 0; k < 9; k++) if (orb(k * 0.6981f + t * 0.0f, 13, 5, x, y)) { static const RGB C[3] = {{255, 60, 60}, {80, 220, 100}, {255, 210, 80}}; float m = 0.4f + 0.6f * max(0.0f, fastSin(t * 4 - k * 2.0944f)); cvFillRect(x - 1, y, 2, 2, limCol(C[k % 3].r, C[k % 3].g, C[k % 3].b, m)); }
      if (orb(t, 15, 6, x, y)) { cvFillRect(x - 3, y - 3, 7, 6, canvas.color565(40, 150, 70)); cvVLine(x, y - 3, 6, canvas.color565(255, 80, 70)); cvHLine(x - 3, y - 1, 7, canvas.color565(255, 80, 70)); giPixel(x - 1, y - 4, canvas.color565(255, 210, 80)); giPixel(x + 1, y - 4, canvas.color565(255, 210, 80)); }
      break;
  }
}
void updateFarewellFish(Fish &f, float dt, float step) {
  const float len = farewellLen(f.species), d = f.targetVx >= 0 ? 1.0f : -1.0f; int a, b, lo, hi; farewellRoom(f.species, a, b, lo, hi);
  f.turnScale += constrain(d - f.turnScale, -3.6f * dt, 3.6f * dt); f.tailPhase += 0.20f * step; f.sleeping = false; f.angryTimer = 0;
  // 在哪裡老了就從哪裡離開；太靠邊、旁邊的東西放不下才往裡挪一點
  float k = min(1.0f, 2.4f * dt), xa = VIEW_X0 + (d > 0 ? b : a), xb = VIEW_X1 - (d > 0 ? a : b); f.vx *= 1 - k; f.vy *= 1 - k; f.x += f.vx * step; f.y += f.vy * step;
  f.x += (constrain(f.x, xa, xb) - f.x) * k; f.y += (constrain(f.y, (float)lo, (float)hi) - f.y) * k;
  if (f.species == SP_NIAN && f.dyingProgress * len < 3.3f && crab.active && !crab.dying && crabRide == 0 && crab.mode <= CRAB_HIDE) { crab.mode = CRAB_WAVE; crab.stateTimer = max(crab.stateTimer, 0.4f); }   // 螃蟹揮著鉗子丟鞭炮
  f.fullness += (92.0f - f.fullness) * k; f.dyingProgress += dt / len;
  if (f.dyingProgress < 1.0f) return;
  f.dying = false; dirtyNeedSave = true;
  f.active = false;
}
void drawFarewellScene(const Fish &f, float t) {
  const float u = f.dyingProgress * farewellLen(f.species), d = f.targetVx >= 0 ? 1.0f : -1.0f, X = f.x, Y = f.y, mid = (VIEW_X0 + VIEW_X1) * 0.5f;
  auto sm = [&](float a, float b) { float q = constrain((u - a) / (b - a), 0.0f, 1.0f); return q * q * (3 - 2 * q); };
  auto lin = [&](float a, float b) { return constrain((u - a) / (b - a), 0.0f, 1.0f); };
  const float bob = fastSin(t * 2.4f) * 2;
  switch (f.species) {
    case SP_SKELETON: {                                       // 死神用鐮刀劃開一道裂縫，讓牠游進去
      const float rx = X + d * 36, px = X + d * 68, py = Y - 6 + bob, in = sm(1.0f, 2.0f) * (1 - sm(6.8f, 7.8f)), open = sm(2.7f, 3.5f) * (1 - sm(5.9f, 6.6f));
      for (int k = 0; k < 6; k++) { LimP w = {true, (uint8_t)(k * 3 + 1), px, py + 16, fmodf(t * 0.8f + k * 0.35f, 2.1f), 0.0f}; if (in > 0.06f) drawWisp(w, 0.8f * min(1.0f, 0.3f + in), false); }
      static const RGB P[4] = {{52, 46, 78}, {112, 98, 156}, {236, 246, 242}, {60, 255, 130}};
      float th = -0.55f + 0.25f * fastSin(u * 2) * (1 - sm(2.0f, 2.3f)) - 0.35f * sm(2.0f, 2.4f) + 2.6f * sm(2.4f, 2.75f) - 1.7f * sm(3.4f, 4.2f), sn = fastSin(th), cs = fastCos(th), hx = px - d * 10, hy = py + 2;      // 鐮刀
      if (in > 0.05f) { const float gx = hx - d * (sn * 26 + cs * 10), gy = hy - cs * 26 + sn * 10; glowDisc((int)gx, (int)gy, 15, {30, 190, 100}, (0.26f + 0.06f * fastSin(t * 5)) * in); }
      drawArt(ART_REAPER, 22, px, py, 2, d > 0, P, 4, in);
      if (in > 0.05f) {
        if (u > 2.42f && u < 3.2f) for (int k = 0; k < 26; k++) {  // 揮過去留下的一道綠光
          const float a = -0.9f + 2.6f * k / 25.0f, m = min(1.0f, (3.2f - u) * 1.8f) * k / 25.0f; if (a > th) break; for (int r = 30; r < 39; r += 2) { int qx = (int)(hx - d * (fastSin(a) * r + fastCos(a) * 9)), qy = (int)(hy - fastCos(a) * r + fastSin(a) * 9); backBox(qx, qy, 3, 2, limCol(70, 255, 150, m * (r - 24) / 15)); }
        }
        drawScythe(hx, hy, th, d, in);
      }
      if (open > 0.02f || (u > 2.45f && u < 3.0f)) {          // 裂縫
        int H = (int)(34 * sm(2.45f, 2.8f)); float W = 11 * open;
        static uint16_t rp[256]; if (!rp[0]) for (int k = 0; k < 256; k++) { const int g = 26 + (int)(24 * sinLUT[k]); rp[k] = canvas.color565(4, (uint8_t)max(8, g), (uint8_t)max(10, g / 2 + 8)); }
        const int ph = (int)(fmodf(t * 7, 6.2831853f) * 10430.4f);
        for (int y = -H; y <= H; y++) { float q = 1 - (float)(y * y) / (H * H + 1); int w = (int)(W * q + fastSin(y * 0.7f + t * 6) * open * 1.2f), cx = (int)rx + (int)(fastSin(y * 0.35f) * 2), yy = (int)Y + y;
          cvFillRect(cx - w - 1, yy, w * 2 + 3, 1, canvas.color565(70, 255, 140)); if (w > 0) for (int x = -w; x <= w; x++) giPixel(cx + x, yy, rp[((x * 6258 + y * 2608 - ph) >> 8) & 255]); }
        glowDisc((int)rx, (int)Y, 40, {30, 190, 100}, 0.35f * max(open, 0.3f));
      }
      float go = sm(3.6f, 5.8f); if (go < 1) farewellFish(f, t, X + d * 82 * go, Y + bob * (1 - go), 0, d, 1, 1, rx);
      } break;
    case SP_FORTUNE: {                                        // 腳下生出祥雲，載著牠飛上天
      float k = sm(1.0f, 2.2f), q = lin(2.6f, 6.8f); q *= q; float x = X + d * 105 * q + fastSin(u * 3) * 3, y = Y - 175 * q + bob;
      for (int i = 0; i < 16; i++) { float a = u - 1.4f - i * 0.28f; if (a > 0 && a < 1.8f) { float g = constrain((u - a - 2.6f) / 4.2f, 0.0f, 1.0f); g *= g; drawCoin((int)(X + d * 105 * g + (i * 37 % 60 - 30)), (int)(Y - 175 * g + 16 - 12 * a + 40 * a * a), a * 7 + i, min(1.0f, (1.8f - a) * 2)); } }
      for (int i = 1; i <= 3; i++) if (q > 0.02f) { float g = lin(2.6f + i * 0.35f, 6.8f + i * 0.35f); g *= g; drawAuspicious((int)(X + d * 105 * g), (int)(Y - 175 * g) + 22, 0.42f - i * 0.09f, t); }
      drawAuspicious((int)x, (int)y + 20, k, t); farewellFish(f, t, x, y, -0.25f * min(1.0f, q * 6), d, 1, 0, 0); drawAuspicious((int)x - (int)(d * 4), (int)y + 26, k * 0.62f, t + 2);
      } break;
    case SP_NIAN: {                                           // 螃蟹丟鞭炮，牠嚇得逃走
      float cx = crab.active ? crab.x : X - d * 40, run = X >= cx ? 1.0f : -1.0f, q = lin(3.6f, 5.4f), sh = 0; for (int k = 0; k < 3; k++) { float a = u - 1.9f - k * 0.75f; if (a > 0 && a < 0.6f) sh = max(sh, 1 - a / 0.6f); }
      float turn = d + (run - d) * sm(3.2f, 3.6f), x = X + run * 230 * q * q + fastSin(u * 70) * 2.5f * sh, y = Y - 16 * fastSin(min(1.0f, sh) * 3.14159f) - 18 * q;
      if (q > 0) for (int k = 0; k < 6; k++) cvFillRect((int)(x - run * (34 + k * 5 % 13)), (int)y - 15 + k * 6, 14 + k * 7 % 10, 1, limCol(200, 230, 255, 0.8f - k * 0.08f));
      farewellFish(f, t, x, y, 0.30f * fastSin(u * 40) * sh, turn, 1, 0, 0);
      if (u > 1.9f && q < 0.5f) { uint16_t c = canvas.color565(255, 224, 70); int ex = (int)x + (int)(turn * 20), ey = (int)y - 32 + (int)(fastSin(u * 14) * 2); cvFillRect(ex, ey, 3, 8, c); cvFillRect(ex, ey + 10, 3, 3, c); cvFillRect(ex - 6, ey + 1, 2, 6, c); cvFillRect(ex - 6, ey + 9, 2, 2, c); }
      for (int k = 0; k < 3; k++) { float a = u - 1.2f - k * 0.75f, tx = X + (k - 1) * 22, ty = Y + (k == 1 ? -22 : 14);
        if (a > 0 && a < 0.7f) { float e = a / 0.7f; int bx = (int)(cx + (tx - cx) * e), by = (int)(VIEW_Y1 - 18 + (ty - VIEW_Y1 + 18) * e - 26 * fastSin(e * 3.14159f)); cvFillRect(bx - 2, by - 4, 5, 9, canvas.color565(230, 40, 44)); cvFillRect(bx - 2, by - 1, 5, 2, canvas.color565(255, 210, 80)); cvFillRect(bx + (int)(fastSin(u * 60) * 2), by - 7, 2, 2, canvas.color565(255, 250, 190)); }
        for (int j = 0; j < 5; j++) drawBang((int)tx + (j * 17 % 30 - 14), (int)ty + (j * 11 % 26 - 12), (a - 0.7f - j * 0.08f) * 1.9f, j + k); }
      for (int k = 0; k < 7; k++) { float a = u - 3.7f - k * 0.12f; if (a > 0 && a < 1.9f) drawEnvelope((int)(X + (k * 29 % 60 - 30) + run * a * 14), (int)(Y - 24 * a + 34 * a * a), min(1.0f, (1.9f - a) * 2)); }
      } break;
    case SP_RABBIT: {                                         // 嫦娥從月亮下來接牠
      float m = sm(0.4f, 1.8f) * (1 - sm(10.8f, 11.7f)), dn = sm(1.2f, 3.2f), hug = sm(3.2f, 4.7f), go = sm(4.9f, 7.9f), sh = sm(8.2f, 9.1f) * (1 - sm(10.1f, 10.8f)); const int mx = (int)mid, my = VIEW_Y0 + 46, R = 31;
      uint16_t mc[2][2]; for (int k = 0; k < 2; k++) { float q = (k ? 0.46f : 0.62f) * m; mc[k][0] = limCol(255, 236, 164, q); q *= 1 - 0.62f * sh; mc[k][1] = limCol(255, 230, 170, q); }
      static uint32_t shB[63][2]; static int shN = 0; if (u < 0.5f) shN = 0; for (int n = 0; n < (sh > 0.02f ? 63 : 1) && shN < 63 && u >= 0.5f; n++, shN++) { shB[shN][0] = shB[shN][1] = 0; for (int x = -R; x <= R; x++) if (changeShadow(x * 1.62f, (shN - R) * 1.62f, d > 0)) shB[shN][(x + R) >> 5] |= 1UL << ((x + R) & 31); }
      for (int y = -R; y <= R; y++) { int h = (int)sqrtf((float)(R * R - y * y)); for (int x = -h; x <= h; x++) backPix(mx + x, my + y, mc[(x + 11) * (x + 11) + (y + 8) * (y + 8) < 44 || (x - 10) * (x - 10) + (y - 11) * (y - 11) < 64 || (x - 6) * (x - 6) + (y + 14) * (y + 14) < 16][sh > 0.02f && (shB[y + R][(x + R) >> 5] >> ((x + R) & 31) & 1)]); }
      if (u >= 7.9f) { if (u < 8.5f) { float q = 1 - (u - 7.9f) / 0.6f; int r = (int)(5 * q); uint16_t c = limCol(255, 250, 220, q); cvHLine(mx - r, my, r * 2 + 1, c); cvVLine(mx, my - r, r * 2 + 1, c); } break; }      // 飛到看不見，閃一下
      const float z = 1 - 0.88f * go, x0 = X + d * (50 - 24 * hug), cx = x0 + (mx - x0) * go, y0 = VIEW_Y0 - 60 + (Y - 6 - VIEW_Y0 + 60) * dn + bob * z, cy = y0 + (my - y0) * go, x = X + (cx + d * 9 * z - X) * hug, y = Y + (cy + 10 * z - Y) * hug;
      static const RGB P[16] = {{46, 52, 118}, {255, 222, 204}, {244, 246, 255}, {124, 212, 250}, {66, 124, 226}, {255, 140, 184}, {124, 142, 226}, {250, 168, 164}, {255, 206, 84}, {44, 78, 172}, {190, 164, 244}, {252, 228, 146}, {158, 236, 208}, {30, 28, 68}, {0, 0, 0}, {70, 80, 164}};
      static float rbx[2][34], rby[2][34]; if (rbx[0][0] == 0.0f) for (int k = 0; k < 34; k++) { const float e = k / 33.0f; rbx[1][k] = 20 + 10 * fastSin(e * 2.9f); rbx[0][k] = 12 + 18 * fastSin(e * 2.0f); rby[1][k] = 8 + 20 * e; rby[0][k] = -1 - 4 * fastSin(e * 5) + 16 * e * e; }
      const int rw = z > 0.6f ? 2 : 1; for (int j = 0; j < 4; j++) { const bool pk = j > 1; const float g = j & 1 ? z : -z, ph = j * 1.3f - t * 2.6f; const uint16_t c = pk ? canvas.color565(255, 140, 184) : canvas.color565(124, 212, 250); for (int k = 0; k < 34; k++) { const float q = fastSin(k * 0.1515152f + ph) * k * (3.0f / 33.0f) * z; cvFillRect((int)(cx + g * rbx[pk][k] + q), (int)(cy + z * rby[pk][k] + q), rw, rw, c); } }      // 飄帶
      drawChange(cx, cy, d > 0, P, t, z); drawChangeArm(cx, cy, P, t, hug, z, d > 0 ? 1 : -1, false); farewellZoom = (1 - 0.12f * hug) * z; farewellFish(f, t, x, y, -0.16f * hug, d, 1, 0, 0); farewellZoom = 1; drawChangeArm(cx, cy, P, t, hug, z, d > 0 ? -1 : 1, true);      // 兔子夾在身體和手中間，看起來是抱著的
      if (u > 3.2f && u < 4.8f) { int hx = (int)((x + cx) * 0.5f), hy = (int)(min(y, cy) - 22 - (u - 3.2f) * 9); uint16_t c = limCol(255, 90, 130, min(1.0f, (4.8f - u) * 2)); cvFillRect(hx - 4, hy - 2, 4, 3, c); cvFillRect(hx + 1, hy - 2, 4, 3, c); cvFillRect(hx - 4, hy, 9, 2, c); cvFillRect(hx - 2, hy + 2, 5, 2, c); giPixel(hx, hy + 4, c); }
      for (int k = 0; k < 14; k++) { float q = u - 5.0f - k * 0.2f, e = min(1.0f, k / 13.0f); if (q > 0 && q < 1.4f) { uint16_t c = limCol(255, 236, 160, min(1.0f, (1.4f - q) * 1.6f)); e = e * e * (3 - 2 * e); int sx = (int)(X + d * 26 + (mx - X - d * 26) * e + (k * 37 % 50 - 25) * (1 - e * 0.8f)), sy = (int)(Y + 14 + (my - Y - 14) * e + q * 8); cvHLine(sx - 2, sy, 5, c); cvVLine(sx, sy - 2, 5, c); } }
      } break;
    case SP_DRAGONBOAT: {                                     // 鼓聲一響，跟一隊小龍舟衝過終點
      float in = sm(0.6f, 1.2f) * (1 - sm(4.4f, 5.2f)), q = lin(3.2f, 5.6f); q *= q; const int fin = (int)(X + d * 84), dx = (int)(X - d * 14), dy = (int)Y + 44; const float x = X + d * 270 * q, y = Y + bob;
      static const RGB DP[4] = {{196, 40, 40}, {255, 214, 90}, {150, 24, 30}, {250, 236, 206}}, BP[6] = {{40, 176, 110}, {255, 206, 80}, {230, 60, 50}, {255, 224, 196}, {90, 140, 240}, {20, 20, 30}};
      static const float BEAT[6] = {1.0f, 1.45f, 1.9f, 2.3f, 2.65f, 2.95f}; float hit = 0;
      for (float b : BEAT) { float a = u - b; if (a > 0 && a < 0.8f) { hit = max(hit, 1 - a * 5); canvas.drawCircle(dx, dy, (int)(16 + a * 50), limCol(255, 206, 90, 0.8f - a)); } }
      if (in > 0.03f) { drawArt(ART_DRUM, 8, dx, dy, 2, false, DP, 4, in); for (int j = -1; j <= 1; j += 2) { int hy = dy - 22 + (int)(12 * hit); cvLine(dx + j * 16, dy - 26, dx + j * 5, hy, limCol(214, 160, 90, in)); cvFillRect(dx + j * 5 - 1, hy, 3, 3, limCol(255, 90, 70, in)); } }
      float post = sm(1.6f, 2.4f) * (1 - sm(5.8f, 6.8f)); bool cut = (x + d * 26 - fin) * d > 0; float ca = max(0.0f, u - 4.35f);
      if (post > 0.03f) { for (int j = -1; j <= 1; j += 2) { int py = (int)Y + j * 40; cvFillRect(fin - 2, py - 5, 5, 11, limCol(255, 206, 80, post)); cvFillRect(fin - 1, py - 3, 3, 7, limCol(220, 50, 46, post)); }
        for (int k = 0; k < 18; k++) { int yy = (int)Y - 34 + k * 4; float sw = cut ? (17 - abs(k * 2 - 17)) * min(1.0f, ca * 2) * 1.3f : fastSin(t * 5 + k * 0.5f) * 1.5f; cvFillRect(fin + (int)(d * sw) - 2, yy, 4, 4, limCol(k & 1 ? 255 : 230, k & 1 ? 255 : 44, k & 1 ? 255 : 48, cut ? post * max(0.0f, 1 - ca * 0.9f) : post)); } }
      for (int k = 0; k < 3; k++) { float bi = sm(1.4f + k * 0.2f, 3.0f + k * 0.1f), bx = X - d * (180 - (142 - k * 14) * bi) + d * 285 * q, by = Y + (k == 0 ? -34 : k == 1 ? 25 : -16) + fastSin(t * 5 + k * 2) * 2; if (k == 2) bx -= d * 26; drawArt(ART_BOAT, 6, bx, by, 2, d < 0, BP, 6, 1); if (q > 0) for (int j = 0; j < 4; j++) cvFillRect((int)(bx - d * (18 + j * 6)), (int)by + 5 - (j & 1) * 2, 3, 1, limCol(150, 224, 255, 0.9f - j * 0.18f)); }
      if (q > 0) for (int j = 0; j < 8; j++) cvFillRect((int)(x - d * (30 + j * 5)), (int)y + (j % 3 - 1) * 5, 4, 1, limCol(150, 224, 255, 0.9f - j * 0.1f));
      farewellFish(f, t, x - d * 8 * sm(2.9f, 3.2f) * (1 - min(1.0f, q * 9)), y, 0, d, 1, 0, 0);
      static const RGB CF[5] = {{255, 120, 170}, {255, 220, 80}, {110, 210, 130}, {110, 180, 255}, {255, 90, 70}};
      if (cut) for (int k = 0; k < 24; k++) { float a = ca - k % 4 * 0.05f; if (a <= 0 || a > 2) continue; const RGB &c = CF[k % 5]; cvFillRect((int)(fin + (k * 37 % 80 - 40) * min(1.0f, a * 1.6f)), (int)(Y + (k * 23 % 50 - 40) - 24 * a + 26 * a * a), 2, 3, limCol(c.r, c.g, c.b, 2 - a)); }
      } break;
    case SP_EGGFISH: {                                        // 自己變成一顆彩蛋：蛋殼從肚子長上來，臉和尾巴縮進去，鼓成大彩蛋，再裂開飛出一群蝴蝶
      float grow = sm(2.2f, 3.1f) + 0.10f * fastSin(lin(2.2f, 3.5f) * 9.42f) * (1 - lin(2.2f, 3.5f)), paint = lin(1.0f, 1.9f), burst = sm(5.0f, 5.5f), m = 1 - sm(5.6f, 6.6f), wob = (u > 3.3f && u < 5.0f) ? fastSin(u * 13) * (0.3f + (u - 3.3f) * 2.4f) : 0; const float W = 17 + 1.5f * grow, H = 15 + 7 * grow, by = Y + bob * (1 - sm(2.2f, 3.1f)) - 2 * (1 - sm(2.2f, 3.1f)), jit = (u > 0.7f && u < 1.9f) ? fastSin(u * 40) * 1.2f : 0;
      if (u < 2.9f) { limStill = sm(0.6f, 1.2f); farewellFish(f, t, X + jit, by + 2, 0, d, 1 - 0.80f * sm(1.9f, 2.8f), 0, 0); limStill = 0; }
      if (burst > 0 && m > 0) glowDisc((int)X, (int)Y, (int)(14 + 26 * burst), {255, 236, 150}, 0.7f * m);
      static const RGB C[5] = {{255, 140, 186}, {255, 255, 255}, {255, 220, 96}, {126, 200, 255}, {110, 200, 130}};
      if (paint > 0 && m > 0.03f) for (int v = -(int)H; v <= (int)H; v++) {
        const int y = (int)floorf(v * 32 / H + 0.5f); if (y < -32 || y > 32 || (paint < 1 && v < H - paint * (2 * H + 4))) continue;      // v：螢幕上第幾列，y：蛋上的花紋
        const bool edge = paint < 1 && v < H - paint * (2 * H + 4) + 2; int h = (int)(W * sqrtf(1.0f - y * y / 1040.0f) * (y < 0 ? 1 + y * 0.006f : 1));
        for (int sx = -h; sx <= h; sx += 2) { const int x = (int)(sx * 26 / W);
          int zig = abs((x + 64) % 12 - 6), seam = abs((x + 60) % 10 - 5) - 2; bool top = y < seam;
          int yy = (int)(by + v + (top ? -30 * burst : 20 * burst)), xx = (int)(X + jit + sx + wob * (32 - y) * 0.05f + (top ? -d : d) * 10 * burst);
          int b = y < -20 ? 0 : y < -17 + zig / 2 ? 1 : y < 2 ? 2 : y < 5 + zig / 2 ? 1 : y < 21 ? 3 : 0;
          if (b == 2 && (x + 60) % 10 < 3 && (y + 40) % 9 < 3) b = 4; if ((b == 3 || b == 0) && (x + 60) % 12 < 3 && (y + 40) % 8 < 2) b = 1;
          bool crack = u > 4.0f && burst < 0.5f && abs(y - seam) <= 1 && abs(x) < (u - 4.0f) * 30, rim = abs(sx) >= h - 1; float lt = rim ? 0.6f : (x < -h / 3 && y < -6) ? 1.12f : 1.0f;
          cvFillRect(xx, yy, 2, 1, edge ? canvas.color565(255, 255, 255) : crack ? canvas.color565(70, 40, 60) : limCol(min(255.0f, C[b].r * lt), min(255.0f, C[b].g * lt), min(255.0f, C[b].b * lt), m));
        }
      }
      if (burst > 0) for (int k = 0; k < 9; k++) { float a = u - 5.05f - k % 3 * 0.12f; if (a <= 0) continue; float an = -1.5708f + (k - 4) * 0.33f, r = 74 * a; drawButterfly((int)(X + fastCos(an) * r * 0.85f + fastSin(u * 5 + k * 2) * 5), (int)(Y + fastSin(an) * r - 8 * a * a + fastSin(u * 7 + k) * 4), k, u); }
      } break;
    case SP_SKYLAMP: {                                        // 火越燒越旺，慢慢飛上天
      float g = sm(0.6f, 2.0f), q = lin(1.6f, 7.2f); q = q * q * 0.6f + q * 0.4f; float x = X + fastSin(u * 1.3f) * 9 * g, y = Y - 190 * q;
      for (int k = 0; k < 12; k++) { float a = u - 1.8f - k * 0.26f; if (a > 0) { int ly = (int)(VIEW_Y1 - 30 - a * (34 + k % 4 * 7)); if (ly > VIEW_Y0 - 8) drawMiniLamp((int)(VIEW_X0 + 14 + k * 67 % 192 + fastSin(a * 1.7f + k) * 5), ly, min(1.0f, a * 2)); } }
      glowDisc((int)x, (int)y + 14, (int)(24 + 12 * g + 2 * fastSin(t * 9)), {255, 140, 40}, 0.55f * g);
      for (int k = 0; k < 8; k++) { float a = fmodf(t * 1.1f + k * 0.125f, 1.0f); backPix((int)(x + (k * 7 % 13 - 6) + fastSin(a * 6 + k) * 3), (int)(y + 26 + a * 24), limCol(255, 180, 70, (1 - a) * g)); }
      limStill = sm(0.1f, 1.2f); farewellFish(f, t, x, y, 0, d, 1, 0, 0); limStill = 0;      // 像天燈一樣靜靜飄上去，不游了
      } break;
    case SP_SANTA: {                                          // 馴鹿雪橇來接牠
      float in = sm(0.9f, 3.0f), q = lin(4.0f, 7.4f); q *= q; const float sx = X - d * 200 * (1 - in) + d * 260 * q, sy = Y + 26 - 78 * (1 - in) - 130 * q + bob, hop = fastSin(lin(2.9f, 3.7f) * 3.14159f);
      static const RGB DP[6] = {{182, 118, 70}, {236, 196, 146}, {240, 214, 160}, {255, 54, 54}, {110, 70, 46}, {20, 14, 14}}, SR[2] = {{216, 36, 44}, {255, 208, 80}};
      for (int k = 0; k < 16; k++) { float a = fmodf(u * 1.2f + k * 0.0625f * 2, 1.0f); if (in > 0.05f && (in < 0.98f || q > 0)) drawFlake((int)(sx - d * (26 + a * 60)), (int)(sy + 6 + (k * 13 % 18 - 9) + a * 14), k % 3 ? 1 : 2, 1 - a); }
      if (in > 0) cvLine((int)(sx + d * 20), (int)sy - 2, (int)(sx + d * 88), (int)sy - 8, canvas.color565(255, 208, 80));
      if (in > 0) for (int k = 1; k >= 0; k--) { bool go = in < 0.98f || q > 0; float gb = go ? fastSin(u * 13 + k * 1.6f) * 3 : 0; drawArt(ART_DEER, 11, sx + d * (46 + k * 32), sy - 4 + gb - 3 * k * q, 2, d < 0, DP, 6, 1); }
      float ride = sm(3.0f, 3.7f); farewellFish(f, t, X + (sx - d * 3 - X) * ride, Y + bob * (1 - ride) + (sy - 21 - Y) * ride - 16 * hop, -0.2f * min(1.0f, q * 5), d, 1, 0, 0);
      if (in > 0) drawArt(ART_SLEIGH, 11, sx, sy, 2, d < 0, SR, 2, 1);
      for (int k = 0; k < 9; k++) { float a = u - 4.2f - k * 0.22f; if (a > 0 && a < 1.8f) { float g = lin(4.0f, 4.0f + 3.4f); drawGift((int)(X + d * k * k * 2.6f - d * 10), (int)(Y + 20 - k * k * 1.2f + 10 * a + 24 * a * a), k, min(1.0f, (1.8f - a) * 2) * (g > 0 ? 1 : 0)); } }
      } break;
    case SP_ICE: {                                            // 寒氣凝成一朵大冰晶花，牠在裡面發藍光，碎開化成雪花和極光
      const float bloom = sm(1.0f, 3.0f), burst = lin(4.7f, 5.9f), gone = sm(4.7f, 5.3f), pulse = 0.5f + 0.5f * fastSin(u * 5.0f), rot = 0.10f * fastSin(u * 0.9f), au = sm(5.0f, 6.3f) * (1 - sm(7.4f, 8.5f));
      if (au > 0.02f) for (int x = VIEW_X0; x <= VIEW_X1; x += 3) for (int b = 0; b < 2; b++) {      // 兩道極光：慢慢往上飄、像布幕一樣擺
        const float w = fastSin(x * 0.030f + u * 1.1f + b * 2.4f) * 13 + fastSin(x * 0.071f - u * 0.8f + b) * 6; const int base = (int)(VIEW_Y0 + 104 + b * 34 + w - 34 * sm(5.0f, 8.5f)), h = 34 + (int)(9 * fastSin(x * 0.11f + u * 2.2f + b * 3));
        const float side = min(1.0f, min(x - VIEW_X0, VIEW_X1 - x) / 40.0f), ray = 0.72f + 0.28f * fastSin(x * 0.23f + u * 1.7f);
        for (int k = 0; k < 7; k++) { const float q = k / 6.0f, m = au * side * ray * (1 - q) * 0.62f; if (m > 0.03f) backBox(x, base - (k + 1) * h / 7, 3, h / 7 + 1, limCol(60 + 130 * q, 255 - 130 * q, 170 + 80 * q, m)); }
      }
      if (u < 4.7f) for (int k = 0; k < 18; k++) {              // 寒氣繞著牠捲進來
        float a = fmodf(u * 0.7f + k * 0.0556f, 1.0f), an = k * 2.4f + a * 2.6f, r = 62 * (1 - a) + 8, m = min(1.0f, a * 3) * min(1.0f, u * 1.6f) * (1 - sm(3.2f, 4.2f)); if (m > 0.05f) drawFlake((int)(X + fastCos(an) * r), (int)(Y + fastSin(an) * r * 0.9f), 1 + k % 2, m);
      }
      if (bloom > 0.02f) {
        const uint16_t lt = canvas.color565(206, 244, 255), md = canvas.color565(118, 206, 255), dk = canvas.color565(46, 128, 222), wh = canvas.color565(255, 255, 255);
        for (int pass = 0; pass < 2; pass++) for (int k = 0; k < 6; k++) {      // 先畫後面六片短的，再畫前面六片長的
          const float an = rot + k * 1.0471976f + (pass ? 0.5235988f : 0.0f), g = constrain(bloom * 1.5f - (pass ? 0.25f : 0.5f) * (k % 3) * 0.33f, 0.0f, 1.0f), L = (pass ? 48 : 31) * g, wd = pass ? 7.5f : 9.0f, cs = fastCos(an), sn = fastSin(an);
          const float fly = burst * (2 - burst) * (pass ? 62 : 46), z = 1 - burst; if (L < 4 || z <= 0.04f) continue;
          const float tw = burst * (k & 1 ? 2.6f : -2.6f), c2 = fastCos(an + tw), s2 = fastSin(an + tw), mx = X + cs * (L * 0.5f + fly), my = Y + sn * (L * 0.5f + fly) + 26 * burst * burst;      // 每一片的中心；碎開時往外飛、邊轉邊變小
          const float hl = L * 0.5f * z, hw = wd * min(1.0f, g * 1.4f) * z; const int ax = (int)(mx - c2 * hl), ay = (int)(my - s2 * hl), bx = (int)(mx + c2 * hl), by = (int)(my + s2 * hl), px = (int)(mx + c2 * hl * 0.2f - s2 * hw), py = (int)(my + s2 * hl * 0.2f + c2 * hw), qx = (int)(mx + c2 * hl * 0.2f + s2 * hw), qy = (int)(my + s2 * hl * 0.2f - c2 * hw);
          canvas.fillTriangle(ax, ay, bx, by, px, py, pass ? md : dk); canvas.fillTriangle(ax, ay, bx, by, qx, qy, pass ? lt : md);
          cvLine(ax, ay, bx, by, pass ? wh : lt); cvLine(px, py, bx, by, pass ? lt : md); cvLine(qx, qy, bx, by, pass ? wh : lt);
          if (pass && g > 0.75f && burst <= 0) for (int e = -1; e <= 1; e += 2) { const float a2 = an + e * 0.8f, r0 = L * 0.72f, r1 = 9 * (g - 0.75f) * 4; cvLine((int)(X + cs * r0), (int)(Y + sn * r0), (int)(X + cs * r0 + fastCos(a2) * r1), (int)(Y + sn * r0 + fastSin(a2) * r1), lt); }      // 枝上的小冰針
        }
      }
      if (gone < 1) { const float hold = sm(1.0f, 2.2f); limStill = hold; farewellFish(f, t, X, Y + bob * (1 - hold), 0, d, 1, gone > 0 ? 2 : 0, gone); limStill = 0; }
      const float shell = sm(2.4f, 3.3f) * (burst > 0 ? 0.0f : 1.0f);
      if (shell > 0.03f) {                                      // 牠外面一塊透明的六角冰，裡面一明一暗的藍光
        const int R = (int)(30 * shell); const uint16_t tint = canvas.color565(60, 150 + (int)(60 * pulse), 255), rim = canvas.color565(214, 246, 255);
        for (int y = max(-R, VIEW_Y0 - (int)Y); y <= min(R, VIEW_Y1 - (int)Y); y++) {
          const int w = min(R * 26 / 30, (R - abs(y)) * 52 / 30); uint16_t *row = canvasBuf + ((int)Y + y) * SCREEN_W + (int)X;
          for (int x = max(-w, VIEW_X0 - (int)X); x <= min(w, VIEW_X1 - (int)X); x++) row[x] = (abs(x) >= w - 1) ? swap565(rim) : swap565(mix565(swap565(row[x]), tint, 6 + (int)(7 * pulse)));
        }
        if (u > 4.0f) { const int n = min(6, (int)((u - 4.0f) * 10)); int px = (int)X - 12, py = (int)Y - 22; for (int k = 1; k <= n; k++) { const int x = (int)X - 12 + (k & 1 ? 12 : 0) + k * 2, y = (int)Y - 22 + k * 7; cvLine(px, py, x, y, TFT_WHITE); if (k == 2) cvLine(x, y, x + 15, y - 5, TFT_WHITE); if (k == 4) cvLine(x, y, x - 12, y + 5, TFT_WHITE); px = x; py = y; } }
      }
      if (bloom > 0.1f && burst < 1) glowDisc((int)X, (int)Y, (int)(40 + 18 * bloom + 30 * burst), {50, 150, 255}, (0.30f + 0.25f * pulse) * bloom * (1 - burst));
      if (burst > 0 && burst < 0.35f) { const int r = (int)(18 + 130 * burst); for (int k = 0; k < 12; k++) { const float an = k * 0.5236f + 0.2f; cvLine((int)(X + fastCos(an) * r * 0.6f), (int)(Y + fastSin(an) * r * 0.6f), (int)(X + fastCos(an) * r), (int)(Y + fastSin(an) * r), TFT_WHITE); } }
      for (int k = 0; k < 34; k++) {                             // 化成滿缸的雪花，慢慢飄上去
        const float a = u - 4.75f - k % 5 * 0.06f; if (a <= 0) break; const float an = k * 2.39996f, r = (24 + k * 29 % 78) * (1 - expf(-2.2f * a)), m = min(1.0f, (8.4f - u - k % 4 * 0.2f) * 1.2f); if (m > 0.05f) drawFlake((int)(X + fastCos(an) * r * 1.25f + fastSin(u * 1.6f + k) * 5), (int)(Y + fastSin(an) * r * 0.8f - 9 * a * a), 1 + (k % 4 == 0 ? 2 : k & 1), m);
      }
      } break;
    case SP_KOI: {                                            // 躍過鳥居，化成花瓣飛走
      const float tx = X + d * 56, m = sm(0.9f, 1.9f) * (1 - sm(5.8f, 7.0f)), go = sm(2.2f, 4.3f); const int gx = (int)tx, by = (int)Y + 42;
      if (m > 0.03f) { uint16_t r = limCol(226, 62, 44, m), k = limCol(60, 34, 44, m), dk = limCol(166, 36, 32, m), g = limCol(255, 206, 80, m);
        for (int j = -1; j <= 1; j += 2) { for (int y = 0; y < 72; y++) cvFillRect(gx + j * (24 + y / 18) - 3, by - 72 + y, 6, 1, r); cvVLine(gx + j * 25 + 2, by - 60, 56, dk); cvFillRect(gx + j * 28 - 5, by - 3, 10, 5, k); }
        cvFillRect(gx - 32, by - 58, 65, 5, r); for (int x = -40; x <= 40; x++) { int up = x * x / 260; cvFillRect(gx + x, by - 80 - up, 1, 4, k); cvFillRect(gx + x, by - 76 - up, 1, 6, r); } cvFillRect(gx - 4, by - 70, 9, 12, g); cvFillRect(gx - 2, by - 68, 5, 8, r); }
      if (go < 1) farewellFish(f, t, X + d * 100 * go, Y - 20 * fastSin(go * 3.14159f) + bob * (1 - go), -0.5f * fastCos(go * 3.14159f) * min(1.0f, go * 8), d, 1, 1, tx);
      for (int k = 0; k < 34; k++) { float a = u - 2.9f - k * 0.045f; if (a <= 0 || a > 3.2f) continue; float an = k * 2.4f + a * 1.6f, r = 8 + a * (14 + k % 5 * 4); drawPetal((int)(tx + d * a * 14 + fastCos(an) * r), (int)(Y - 14 - a * 26 + fastSin(an) * r * 0.7f), (int)(a * 5 + k) & 1, min(1.0f, (3.2f - a) * 1.2f)); }
      } break;
    case SP_FIREFLY: {                                        // 化成一群螢火蟲，飛上去變成星星
      float g = sm(0.6f, 1.6f) * (1 - sm(2.6f, 3.8f)); glowDisc((int)X, (int)Y, (int)(26 + 10 * g), {170, 220, 60}, 0.6f * g); farewellFish(f, t, X, Y + bob, 0, d, 1, 2, sm(1.4f, 3.6f));
      for (int k = 0; k < 20; k++) { float a = u - 1.5f - k * 0.09f; if (a <= 0) continue; float e = min(1.0f, a / 2.4f); e = e * e * (3 - 2 * e); float x0 = X + (k * 37 % 48 - 24), y0 = Y + (k * 23 % 26 - 13), x1 = VIEW_X0 + 16 + k * 79 % 188, y1 = VIEW_Y0 + 40 + k * 31 % 52;
        int x = (int)(x0 + (x1 - x0) * e + fastSin(a * 4 + k) * 9 * (1 - e)), y = (int)(y0 + (y1 - y0) * e + fastCos(a * 3 + k) * 6 * (1 - e)); float b = (0.6f + 0.4f * fastSin(t * 5 + k * 2)) * (1 - sm(6.4f, 7.4f));
        if (e < 0.97f) { cvFillRect(x, y, 2, 2, limCol(240, 255, 140, b + 0.2f)); glowDisc(x, y, 5, {150, 210, 40}, b * 0.5f); } else { uint16_t c = limCol(255, 250, 200, b); int r = k % 3 ? 2 : 3; cvHLine(x - r, y, r * 2 + 1, c); cvVLine(x, y - r, r * 2 + 1, c); } }
      } break;
    case SP_MAPLE: {                                          // 變成一片大楓葉，隨風飄走
      float ch = sm(1.2f, 2.4f), q = lin(2.8f, 7.2f); q *= q; if (ch < 1) farewellFish(f, t, X, Y + bob, 0, d, 1, 2, ch);
      float x = X + d * 165 * q + fastSin(u * 1.9f) * 16 * sm(2.4f, 3.4f), y = Y + fastSin(u * 2.5f) * 10 * sm(2.4f, 3.4f) - 26 * q;
      drawBigLeaf(x, y, -1.5708f * d * (1 - sm(2.2f, 3.6f)) + fastSin(u * 1.9f + 1) * 0.6f * sm(2.6f, 3.4f) + d * q * 3, 2.3f * ch);
      for (int k = 0; k < 14; k++) { float a = u - 1.8f - k * 0.3f; if (a > 0 && a < 2.4f) drawMapleLeaf((int)(X + (k * 41 % 90 - 50) + d * a * a * 26 + fastSin(a * 4 + k) * 6), (int)(Y + (k * 29 % 56 - 32) + a * 12), (int)(a * 4 + k) & 1, min(1.0f, a * 3) * min(1.0f, 2.4f - a)); }
      } break;
    case SP_SNOW: {                                           // 化成雪，堆成小雪人，從頭開始慢慢融成一灘水，再變成雪花飄走
      // 帽子、鼻子那些原來藏在牠身體裡：魚化掉就露出來，一件件掉到由下往上堆好的雪人身上
      const float w = u - 1.4f, build = sm(2.0f, 4.9f), end = sm(11.7f, 13.1f), fade = 1 - end; const int bx = (int)X, by = VIEW_Y1 - 3;
      auto part = [&](float t0, float rx0, float ry0, float &x, float &y) { const float q = constrain((u - t0) / 0.75f, 0.0f, 1.0f); if (q >= 1) return; const float x0 = X + d * rx0, y0 = Y + bob + ry0; x = x0 + (x - x0) * q; y = y0 + (y - y0) * q * q; };      // 掉下去的路上
      for (int k = 0; k < 40; k++) { float a = u - 1.2f - k * 0.075f; if (a > 0 && a < 2.2f) drawFlake((int)(X + (k * 37 % 54 - 27) * (1 - a * 0.25f) + fastSin(a * 4 + k) * 4), (int)(Y + (k * 23 % 26 - 13) + 14 * a + 20 * a * a), 1 + k % 2, min(1.0f, (2.2f - a) * 2)); }
      for (int k = 0; k < 14; k++) { float a = fmodf(u * 0.32f + k * 0.0714f, 1.0f); if (u > 1 && u < 8.0f) drawFlake((int)(VIEW_X0 + 12 + k * 71 % 196 + fastSin(a * 6 + k) * 5), (int)(VIEW_Y0 + 32 + a * 170), 1, 0.7f * min(1.0f, u - 1) * min(1.0f, 8.0f - u)); }
      const float M[3] = {sm(8.8f, 11.4f), sm(8.2f, 10.7f), sm(7.6f, 10.0f)};      // 下面、中間、頭：頭最先融
      static const float R[3] = {17, 12, 9}; float ry[3], rx[3], cy[3];
      for (int i = 0; i < 3; i++) { ry[i] = R[i] * (1 - 0.96f * M[i]); rx[i] = R[i] * (1 + (i ? 0.55f * M[i] - 0.75f * M[i] * M[i] : 0.75f * M[i])); cy[i] = i ? cy[i - 1] - 0.8f * (ry[i - 1] + ry[i]) : by - 0.88f * ry[0]; }
      const float pool = sm(8.2f, 11.2f) * fade;
      if (pool > 0.03f) {                                       // 底下的水越積越大，水面有亮紋
        fillDisc(bx, by, (int)(38 * pool), 3, limCol(52, 132, 204, 0.95f)); fillDisc(bx, by - 1, (int)(34 * pool), 1, limCol(104, 186, 238, 0.95f));
        for (int k = 0; k < 3; k++) { int w = (int)((7 + k * 3) * pool); cvFillRect(bx + (int)((k * 19 - 20 + 4 * fastSin(u * 1.4f + k * 2)) * pool) - w / 2, by - 1 + k % 2, w, 1, limCol(208, 240, 255, 0.95f)); }
      }
      if (build > 0.01f && build < 0.999f) {                    // 雪一層一層由下往上堆
        const float lev = by - (by - cy[2] + ry[2]) * build;
        for (int y = (int)lev; y <= by; y++) {
          float h = 0; for (int i = 0; i < 3; i++) { const float e = (y - cy[i]) / ry[i]; if (e * e < 1) h = max(h, rx[i] * sqrtf(1 - e * e)); }
          h *= min(1.0f, (y - lev + 1.5f) * 0.24f); const int q = (int)(h + 0.8f * fastSin(y * 1.9f)); if (q < 1) continue;
          cvFillRect(bx - q, y, q * 2 + 1, 1, limCol(170, 204, 236, 1)); if (q > 2) cvFillRect(bx - q, y, q * 2 - 1, 1, limCol(244, 250, 255, 1));
        }
      }
      if (build >= 0.999f && M[0] < 0.995f) {
        for (int i = 0; i < 3; i++) {
          if (ry[i] < 1.2f || rx[i] < 1.5f) continue;
          const float m = M[i]; const uint16_t sn = limCol(244 - 26 * m, 250 - 12 * m, 255, 1), sh = limCol(170 - 40 * m, 204 - 14 * m, 236, 1); const int c = (int)cy[i], rw = (int)rx[i], rh = max(1, (int)ry[i]);
          fillDisc(bx + 1, c + 1, rw, rh, sh);
          for (int k = 0; k < 6; k++) {                          // 邊緣往下淌的水痕，長短不一
            const float q = (k - 2.5f) * 0.36f, L = (3 + k * 5 % 4 + 2 * fastSin(u * 2.2f + k * 2)) * min(1.0f, m * 5) * min(1.0f, (1 - m) * 4); if (L < 1) continue; const int x = bx + (int)(q * rw), y = c + (int)(rh * sqrtf(1 - q * q)) - 1;
            cvFillRect(x - 1, y, 3, (int)L, sn); cvFillRect(x, y + (int)L, 1, 2, limCol(140, 208, 250, 1));
          }
          fillDisc(bx - 1, c, max(1, rw - 2), max(1, rh - 1), sn);
          if (rh > 4) cvFillRect(bx - rw / 2, c - rh / 2, max(1, rw / 3), 1, TFT_WHITE);
        }
        for (int k = 0; k < 12; k++) {                           // 水滴一顆顆滴進水裡，濺起小水圈
          const int i = 2 - k % 3; const float m = M[i], a = fmodf(u * 1.15f + k * 0.37f, 1.0f); if (m < 0.06f || m > 0.94f) continue; const float side = (k & 1 ? 1 : -1) * (0.62f + k % 4 * 0.11f), x = bx + side * rx[i] + side * 3 * a, y0 = cy[i] + ry[i] * 0.5f, y = y0 + (by - y0) * a * a;
          if (a < 0.86f) { cvFillRect((int)x, (int)y - 2, 1, 2, limCol(150, 214, 255, 1)); cvFillRect((int)x - 1, (int)y, 2, 2, limCol(96, 180, 245, 1)); } else { const int w = (int)((a - 0.86f) * 45); cvFillRect((int)x - w, by - 2, 2, 1, limCol(190, 232, 255, 1)); cvFillRect((int)x + w, by - 2, 2, 1, limCol(190, 232, 255, 1)); }
        }
      }
      if (u > 1.1f && fade > 0.02f) {                           // 帽子、眼睛、紅蘿蔔、圍巾、樹枝手：融化時跟著塌下來，掉進水裡漂著
        const float in = sm(1.1f, 1.7f) * fade, flo = fastSin(u * 2.4f) * 1.2f; const uint16_t k = limCol(24, 24, 44, in), kl = limCol(64, 66, 96, in), red = limCol(226, 50, 56, in), rd2 = limCol(182, 32, 44, in), tw = limCol(150, 100, 60, in), org = limCol(255, 140, 40, in);
        const float hy = cy[2], my = cy[1], sink = by - 3; auto fall = [&](float t0, float y) { float a = max(0.0f, w - t0); return min(sink, y + 70 * a * a); };
        const float wv = (w > 4.7f && w < 6.2f) ? fastSin(u * 9) * 5 : 0, dr = M[1];
        for (int z = -1; z <= 1; z += 2) {                      // 樹枝手
          const float len = 11 * (1 + 0.3f * dr); float x0 = bx + z * (int)min(11.0f, max(9.0f, rx[1] - 1)), y0 = min(sink, my), dy = -(z > 0 ? 12 + fabsf(wv) : 9) * (1 - dr) + 9 * dr; part(z > 0 ? 3.65f : 3.5f, z > 0 ? -7 : -4, z > 0 ? 3 : -1, x0, y0);
          const int xa = (int)x0, ya = (int)y0, x1 = xa + z * (int)len, y1 = (int)min(sink + 1, y0 + dy); cvLine(xa, ya, x1, y1, tw); cvLine(xa, ya + 1, x1, y1 + 1, tw); cvLine((xa + x1) / 2, (ya + y1) / 2, (xa + x1) / 2 + z * 4, (ya + y1) / 2 - (int)(5 * (1 - dr)), tw);
        }
        for (int j = 0; j < 2; j++) if (dr < 0.9f) { float x = bx + dr * (j ? 5 : -4), y = min(sink, my + (j ? 5 : -1) * (1 - dr) + dr * 2); part(3.95f + j * 0.12f, -3, j ? 4 : -2, x, y); cvFillRect((int)x, (int)y, 2, 2, k); }
        { float x = bx, neck = min(sink, hy + 0.80f * ry[2]); part(4.2f, 1, 4, x, neck); const int sw = (int)(19 + 7 * M[2]), X0 = (int)x, n = (int)neck, th = M[2] > 0.7f ? 3 : 4; cvFillRect(X0 - sw / 2, n, sw, th, red); cvFillRect(X0 - sw / 2, n + th - 1, sw, 1, rd2); const int tl = (int)min(9.0f, by - neck - 3); if (tl > 0) { cvFillRect(X0 + 4, n + 2, 4, tl, rd2); cvFillRect(X0 + 4, n + 1 + tl, 4, 1, limCol(255, 210, 120, in)); } }
        const float ed = M[2] * 5;                               // 眼睛慢慢往下滑，一高一低
        for (int j = 0; j < 2; j++) { float x = j ? bx + 3 + (int)(M[2] * 3) : bx - 4 - (int)(M[2] * 2), y = fall(j ? 8.2f : 8.0f, hy - 3 + ed * (j ? 0.5f : 1)); part(4.6f + j * 0.12f, j ? 14 : 8, -3, x, y); cvFillRect((int)x, (int)y, 2, M[2] > 0.6f ? 2 : 3, k); }
        { const float a = constrain(w - 7.5f, 0.0f, 0.7f); float x = bx + (int)(d * 16 * a), y = fall(7.5f, hy + M[2] * 4); part(4.85f, 12, 1, x, y); const int nx = (int)x, ny = (int)y; if (d > 0) { cvFillRect(nx, ny, 6, 2, org); cvFillRect(nx + 6, ny + (a > 0), 2, 1, org); } else { cvFillRect(nx - 5, ny, 6, 2, org); cvFillRect(nx - 7, ny + (a > 0), 2, 1, org); } }
        { const float sl = sm(8.6f, 10.1f), top = min(hy - ry[2] * 0.72f, sink - 1); float hx = bx - d * 17 * sl, yy = top + (sink - 1 - top) * sl * sl + (sl > 0.98f ? flo * 0.6f : 0); part(5.1f, 3, -2, hx, yy); const float tilt = -d * (0.45f * fastSin(sl * 3.1416f) + 0.16f * sl) + 0.35f * fastSin(constrain((u - 5.1f) / 0.75f, 0.0f, 1.0f) * 6.283f);      // 帽子歪一邊滑下來，最後浮在水上
          for (int r = 0; r < 11; r++) { const int hw = r == 0 ? 8 : 5, x = (int)(hx + tilt * r * 1.3f), y = (int)yy - r; cvFillRect(x - hw, y, hw * 2 + 1, 1, r == 1 || r == 2 ? red : k); if (r > 2) cvFillRect(x - hw + 1, y, 2, 1, kl); } }
      }
      if (u < 3.0f) farewellFish(f, t, X, Y + bob, 0, d, 1, 2, sm(1.2f, 3.0f));      // 魚蓋在上面，化掉的地方才看得到裡面
      for (int k = 0; k < 30; k++) { const float a = w - 10.3f - k * 0.025f; if (a > 0) drawFlake((int)(bx + (k * 29 % 73 - 36) + fastSin(a * 3 + k) * 6), (int)(by - 4 - (34 + k * 7 % 26) * a - 7 * a * a), 1 + (k % 3 == 0), min(1.0f, a * 4) * min(1.0f, (12.3f - w) * 2.0f)); }
      } break;
  }
}

void drawLimitedFx(const Fish &f, float t, bool front) {
  if (!limNow) return;                                       // 粒子只跟著正在表演的那一條
  const float s = getFishScale(f), a = limNow->a, e = fastSin(a * 3.14159265f), life = limLife(f.species), face = (f.turnScale >= 0.0f) ? 1.0f : -1.0f;
  const bool doing = a > 0.0f;
  const int fx = (int)f.x, fy = (int)f.y;
  static const RGB C6[5] = {{255, 120, 170}, {255, 220, 80}, {110, 210, 130}, {110, 180, 255}, {200, 140, 255}};
  if (!front) {
    if (f.species == SP_RABBIT) {                             // 背後一輪月亮
      int R = (int)((24 + 4 * e) * s), cy = fy - (int)(6 * s) + (doing && a > 0.80f ? (int)(12 * fastSin((a - 0.80f) * 15.708f)) : 0); uint16_t lt = limCol(255, 232, 150, 0.34f + 0.10f * e), dk = limCol(255, 232, 150, 0.24f + 0.10f * e);
      for (int y = -R; y <= R; y++) { int w = (int)sqrtf((float)(R * R - y * y)); for (int x = -w; x <= w; x++) backPix(fx + x, cy + y, ((x + 9) * (x + 9) + (y + 7) * (y + 7) < 26 || (x - 8) * (x - 8) + (y - 10) * (y - 10) < 40) ? dk : lt); }
    } else if (f.species == SP_FIREFLY) {                     // 尾巴的燈一閃一閃，旁邊一群螢火蟲
      float sn = fastSin(f.turnScale * 1.5707963f), bl = max(0.55f + 0.45f * fastSin(t * 3.2f), e);
      glowDisc((int)(f.x - 15 * s * sn), fy + 2, (int)((13 + 7 * bl + 8 * e) * s), {190, 235, 60}, bl * 0.75f);
      for (int k = 0; k < 9; k++) {
        float o = k * 2.4f, x = VIEW_X0 + VIEW_W * 0.5f + (30 + k * 37 % 62) * fastSin(t * (0.42f + k % 3 * 0.17f) + o), y = VIEW_Y0 + VIEW_H * 0.46f + (18 + k * 23 % 44) * fastCos(t * (k % 2 ? 0.63f : 0.38f) + o * 1.7f);
        float an = o + a * 9, g = 0.35f + 0.65f * max(0.0f, fastSin(t * (2 + k % 3) + o)), w = min(1.0f, e * 1.5f);
        x += (f.x + fastCos(an) * 44 - x) * w; y += (f.y + fastSin(an) * 32 - y) * w; g = max(g, w);
        backBox((int)x, (int)y, 2, 2, limCol(240, 255, 140, g)); glowDisc((int)x, (int)y, 4, {150, 210, 40}, g * 0.45f);
      }
    } else if (f.species == SP_SKYLAMP) {                     // 遠遠近近的小天燈往上飄
      for (int k = 0; k < 6; k++) { float q = fmodf(t * 0.07f + k * 0.618f, 1.0f); drawMiniLamp(VIEW_X0 + 22 + k * 33 + (int)(fastSin(q * 6.2831853f + k) * 5), VIEW_Y1 - 44 - (int)(q * 142), min(1.0f, min(q, 1 - q) * 6) * 0.75f); }
    } else if (f.species == SP_DRAGONBOAT && doing && a > 0.50f && a < 0.74f) {
      int len = max(1, (int)(38 * fastSin((a - 0.50f) / 0.24f * 3.14159f))); for (int k = 0; k < 5; k++) for (int x = (k == 2 ? 0 : 3); x < len - abs(k - 2) * 5; x += 2) backBox(fx - (int)(face * (28 * s + x)), fy + 2 + (int)((k - 2) * 3.6f * s * (1 - 0.7f * x / len)), 2, 1, limCol(110, 210, 255, (1 - x / (float)len) * 0.9f));
    }
  }
  for (int i = 0; i < MAX_LIMP; i++) {
    const LimP &p = limNow->p[i]; if (!p.on || p.q >= life) continue;
    const int k = p.k; const float q = p.q;
    switch (f.species) {
      case SP_SKELETON: if ((fastSin(k * 2.4f) > 0) == front) drawWisp(p, s, front); break;                            // 前面、後面輪流冒
      case SP_FORTUNE:  if (front) drawCoin((int)(p.x + (k * 37 % 60 - 30) * s * (1 + q * 0.3f)), (int)(p.y + ((k * 23 % 26 - 19) - 26 * q + 34 * q * q) * s), q * 7 + k, min(1.0f, (1.7f - q) * 2) * min(1.0f, q * 6)); break;
      case SP_RABBIT:   if (!front) { float m = fastSin(q / 2.2f * 3.14159f); int X = (int)(p.x + (k * 41 % 84 - 42) * s), Y = (int)(p.y + (k * 29 % 60 - 30) * s); uint16_t c = limCol(255, 236, 160, m); backPix(X, Y, c); if (m > 0.6f) { backPix(X - 1, Y, c); backPix(X + 1, Y, c); backPix(X, Y - 1, c); backPix(X, Y + 1, c); } } break;
      case SP_DRAGONBOAT: if (!front) { float m = 1 - q / 0.8f; int X = (int)(p.x - p.fx * ((4 + k % 4 * 6) * s + q * 26)), Y = (int)(p.y + (15 - 22 * q + 46 * q * q) * s); backBox(X, Y, 2, 2, limCol(120, 214, 255, m)); backPix(X + 3, Y - 2, limCol(230, 250, 255, m)); } break;
      case SP_EGGFISH:  if (!front) { float m = min(1.0f, (1.9f - q) * 1.5f); const RGB &c = C6[k % 5]; int X = (int)(p.x + (k * 31 % 70 - 35) * s), Y = (int)(p.y - 14 * s + q * 22 + k % 3 * 5); uint16_t cc = limCol(c.r, c.g, c.b, m);
          if (k % 4 == 0) { backBox(X - 2, Y + 1, 6, 1, limCol(255, 255, 255, m)); backBox(X - 1, Y - 2, 4, 6, cc); backBox(X - 2, Y, 6, 3, cc); } else backBox(X, Y, 2, 2, cc); } break;
      case SP_SKYLAMP:  if (!front) { int X = (int)(p.x + fastSin(q * 6 + k) * 5 + k % 5 * 3 - 6), Y = (int)(p.y + 20 * s - q * 22); backPix(X, Y, limCol(255, 196, 80, 1.2f - q)); backPix(X, Y + 1, limCol(255, 120, 40, 1.2f - q)); } break;
      case SP_KOI:      if (front) drawPetal((int)(p.x - p.fx * 10 * s + fastSin(q * 3 + k) * 8 + k % 5 * 5 - 10), (int)(p.y + q * 16), (int)(q * 5 + k) & 1, min(1.0f, 2.4f - q)); break;
      case SP_MAPLE:    if (front) drawMapleLeaf((int)(p.x - p.fx * 14 * s + fastSin(q * 3 + k) * 9), (int)(p.y + q * 17), (int)(q * 5 + k) & 1, min(1.0f, 2.4f - q)); break;
      case SP_NIAN: if (front) { int X = (int)(p.x + (k * 41 % 74 - 37) * s), Y = (int)(p.y - 16 * s + (k * 23 % 30) + q * 9);     // 紅紙屑、紅包
          if (k % 4 == 0) drawEnvelope(X, Y, min(1.0f, (2.0f - q) * 2) * min(1.0f, q * 5)); else if (k % 2) cvFillRect(X + (int)(fastSin(q * 7 + k) * 3), Y, (int)(q * 6) & 1 ? 3 : 1, 2, limCol(255, k % 3 ? 60 : 206, k % 3 ? 50 : 80, min(1.0f, (2.0f - q) * 2))); else cvFillRect(X, Y, 2, 1 + ((int)(q * 6) & 1), limCol(236, 50, 50, min(1.0f, 2.0f - q))); } break;
      case SP_SANTA: if (!front) break; {                      // 小禮物、雪花、金星星輪流飄下來
          float m = min(1.0f, (2.6f - q) * 1.5f) * min(1.0f, q * 4); int X = (int)(p.x - p.fx * 8 * s + (k * 43 % 70 - 35) * s + fastSin(q * 2 + k) * 4), Y = (int)(p.y - 12 * s + q * 19);
          if (k % 3 == 0) drawGift(X, Y, k / 3, m); else if (k % 3 == 1) drawFlake(X, Y, 1, m); else { uint16_t c = limCol(255, 214, 70, m); cvHLine(X - 1, Y, 3, c); cvVLine(X, Y - 1, 3, c); } } break;
      case SP_SNOW: case SP_ICE: if (front) drawFlake((int)(p.x + (k * 43 % 76 - 38) * s + fastSin(q * 2 + k) * 4), (int)(p.y - 20 * s + q * 19), k % 3 == 0 ? 2 : 1, min(1.0f, 2.4f - q) * min(1.0f, q * 4)); break;
    }
  }
  if (!doing || !front) return;
  switch (f.species) {                                        // 動作的大特效
    case SP_NIAN: {                                            // 往前大吼一聲：一圈圈音波，把紅紙屑和紅包都震飛
      const float d = limNow->dir, mx = f.x + d * 26 * s, my = f.y + 3 * s;
      for (int k = 0; k < 5; k++) {
        float q = (a - 0.34f - k * 0.075f) / 0.30f; if (q <= 0 || q >= 1) continue;
        float r = 8 + 50 * q; uint16_t c = limCol(k & 1 ? 255 : 255, k & 1 ? 206 : 96, k & 1 ? 80 : 50, (1 - q) * 1.5f); int n = 10 + (int)(r * 0.8f);
        for (int j = -n; j <= n; j++) { float an = j * 0.75f / n, rr = r + ((j + 64) % 6 < 3 ? 1.5f : 0.0f); cvFillRect((int)(mx + d * fastCos(an) * rr), (int)(my + fastSin(an) * rr), 2, 2, c); }
      }
      if (a > 0.36f) for (int k = 0; k < 20; k++) {
        float q = (a - 0.36f) * LIM_ACT_SEC - k * 0.02f; if (q <= 0 || q > 1.5f) continue; float an = -1.0f + (k * 7 % 20) * 0.1f, v = (46 + k * 13 % 40) * (1 - 0.3f * q) * q; int X = (int)(mx + d * fastCos(an) * v), Y = (int)(my + fastSin(an) * v + 26 * q * q); float m = min(1.0f, (1.5f - q) * 2);
        if (k % 5 == 0) drawEnvelope(X, Y, m); else cvFillRect(X, Y, (int)(q * 9 + k) & 1 ? 3 : 1, 2, limCol(255, k % 3 ? 60 : 206, k % 3 ? 50 : 80, m));
      }
      } break;
    case SP_SANTA:
      for (int k = 0; k < 9; k++) { float q = a * 2.5f - k * 0.08f; if (q > 0 && q < 1.7f) { float an = -1.5708f + (k % 5 - 2) * 0.44f + (k > 4 ? 0.2f : 0.0f); drawGift(fx + (int)(fastCos(an) * 58 * q), fy - 6 + (int)(fastSin(an) * 62 * q + 44 * q * q), k, min(1.0f, (1.7f - q) * 3)); } } break;
    case SP_FORTUNE:
      for (int k = 0; k < 12; k++) { float q = a * 2.5f - k * 0.10f; if (q > 0 && q < 1.3f) { float an = -1.5708f + (k % 7 - 3) * 0.36f; drawCoin(fx + (int)(fastCos(an) * 62 * q), fy - 10 + (int)(fastSin(an) * 72 * q + 62 * q * q), q * 9 + k, min(1.0f, (1.3f - q) * 3)); } } break;
    case SP_EGGFISH:                                           // 打開的蛋身裡蹦出糖果和小彩蛋
      if (a > 0.24f) for (int k = 0; k < 14; k++) {
        float q = (a - 0.24f - k * 0.034f) * LIM_EGG_SEC; if (q <= 0 || q > 1.5f) continue;
        const RGB &c = C6[k % 5]; float m = min(1.0f, (1.5f - q) * 2.5f), vx = limNow->dir * 10 + (k * 7 % 14 - 6.5f) * 6; int X = (int)(f.x + limNow->dir * 6 * s + vx * q), Y = (int)(f.y - 14 * s - 74 * q + 82 * q * q); uint16_t u = limCol(c.r, c.g, c.b, m), w = limCol(255, 255, 255, m);
        if (k % 3 == 0) { cvFillRect(X - 2, Y - 3, 5, 7, u); cvFillRect(X - 3, Y - 1, 7, 4, u); cvFillRect(X - 3, Y, 7, 2, w); }                         // 小彩蛋
        else if (k % 3 == 1) { cvFillRect(X - 2, Y - 2, 5, 4, u); cvFillRect(X - 5, Y - 2, 2, 4, w); cvFillRect(X + 4, Y - 2, 2, 4, w); giPixel(X, Y - 1, w); }      // 包糖果紙的糖
        else cvFillRect(X, Y, 2, 3, u);
      } break;
    case SP_KOI:
      drawOmikuji(fx + (int)(limNow->dir * (26 * s + 16)), fy, a);
      if (a > 0.58f) for (int k = 0; k < 14; k++) { float q = (a - 0.58f) * LIM_KOI_SEC - k * 0.03f; if (q > 0 && q < 1.8f) drawPetal(fx + (int)((k * 37 % 90 - 45) * min(1.0f, 0.4f + q)), fy - 26 - (int)(26 * q) + (int)(38 * q * q), k & 1, min(1.0f, (1.8f - q) * 2)); } break;
    case SP_MAPLE:
      for (int k = 0; k < 12; k++) { float h = k / 12.0f, an = k * 2.4f + a * 14, sn = fastSin(an); drawMapleLeaf(fx + (int)(fastCos(an) * (16 + 26 * h)), fy + 26 - (int)(h * 62) + (int)(sn * 5), k & 1, e * (sn > 0 ? 1.0f : 0.5f)); } break;
    case SP_RABBIT: {                                          // 月餅從月亮上掉下來，飄在嘴邊，一口一口吃掉
      if (a < 0.02f || a > 0.97f) break;
      const float d = limNow->dir, R = max(7.0f, 14.0f * s), in = min(1.0f, (a - 0.02f) / 0.14f), cx = f.x + d * 31 * s, cy = f.y + 4 * s - 70 * (1 - in * in) + fastSin(a * 25) * 1.5f * in;
      const int bites = a < 0.22f ? 0 : min(4, (int)((a - 0.22f) / 0.14f + 0.75f)); const float cut = bites ? -R + bites * R * 0.5f : -99.0f;
      if (bites < 4) {
        const int ri = (int)R; const uint16_t rim = canvas.color565(150, 84, 34), crust = canvas.color565(206, 128, 54), lite = canvas.color565(236, 172, 90), bean = canvas.color565(112, 52, 40), yolk = canvas.color565(255, 164, 36);
        for (int y = -ri; y <= ri; y++) for (int x = -ri; x <= ri; x++) {
          int r2 = x * x + y * y, u = (int)(x * d); if (r2 > ri * ri) continue;
          if (r2 > (ri - 2) * (ri - 2) && ((x + y + 64) & 3) == 0 && r2 > (ri - 1) * (ri - 1)) continue;                     // 花邊
          float w = ((y + 63) % 9 - 4) / 4.5f, edge = cut + 3.0f * (1 - w * w); if (bites && u < edge) continue;              // 牙印
          uint16_t c = r2 > (ri - 2) * (ri - 2) ? rim : (abs(r2 - ri * ri * 45 / 100) < ri) ? rim : (r2 < ri * ri * 36 / 100 && ((x + y + 60) % 5 == 0 || (x - y + 60) % 5 == 0)) ? rim : (x + y < -ri / 2) ? lite : crust;
          if (bites && u < edge + 5 && r2 < (ri - 1) * (ri - 1)) c = r2 < ri * ri * 30 / 100 ? yolk : bean;                    // 豆沙和蛋黃
          giPixel((int)cx + x, (int)cy + y, c);
        }
      }
      for (int n = 0; n < 4; n++) { float q = (a - 0.255f - n * 0.14f) * LIM_CAKE_SEC; if (q <= 0 || q > 0.9f) continue; for (int k = 0; k < 6; k++) cvFillRect((int)(cx - d * R * 0.6f + (k * 7 % 15 - 7) * (0.5f + q * 1.6f)), (int)(cy - 12 * q + k % 3 * 2 + 46 * q * q), 2, 2, k & 1 ? limCol(250, 192, 104, 1.2f - q) : limCol(150, 70, 44, 1.2f - q)); }      // 碎屑
      if (a > 0.80f) for (int k = 0; k < 3; k++) { float q = (a - 0.80f) * LIM_CAKE_SEC - k * 0.12f; if (q <= 0) continue; int X = (int)(f.x + d * 12 * s + (k - 1) * 14), Y = (int)(f.y - 24 * s - q * 20 - (k == 1 ? 5 : 0)); uint16_t c = limCol(255, 110, 150, min(1.0f, (1.0f - q) * 2)); cvFillRect(X - 3, Y - 2, 3, 3, c); cvFillRect(X + 1, Y - 2, 3, 3, c); cvFillRect(X - 3, Y, 7, 2, c); cvFillRect(X - 1, Y + 2, 3, 1, c); giPixel(X, Y + 3, c); }
      } break;
    case SP_DRAGONBOAT: {                                      // 背上一面鼓咚咚響，一排槳越划越快，衝出去搶旗子
      const float d = limNow->dir, b = raceBeat(a), q = b - (int)b, row = min(1.0f, a * 10) * min(1.0f, max(0.0f, 0.78f - a) * 12);
      static const RGB DP[4] = {{196, 40, 40}, {255, 214, 90}, {150, 24, 30}, {250, 236, 206}};
      if (row > 0.03f) {
        const int dx = (int)(f.x - d * 7 * s), dy = (int)(f.y - 16 * s); const float hit = a > 0.10f ? max(0.0f, 1 - q * 3.5f) : 0;
        if (hit > 0) canvas.drawCircle(dx, dy, (int)(8 + 16 * (1 - hit)), limCol(255, 206, 90, hit * row));
        drawArt(ART_DRUM, 8, dx, dy, 1, false, DP, 4, row);
        for (int j = -1; j <= 1; j += 2) { int hy = dy - 10 + (int)(5 * (j > 0 ? hit : 1 - hit)); for (int o = 0; o < 2; o++) cvLine(dx + j * 6 + o, hy - 9, dx + j * 3 + o, hy, limCol(236, 190, 120, row)); }
        for (int k = 0; k < 5; k++) {                          // 槳
          float an = -d * 0.85f * fastCos((b - k * 0.015f) * 6.28319f), x0 = f.x + d * (k * 5.0f - 12) * s, y0 = f.y + 7 * s, x1 = x0 + fastSin(an) * 12 * s, y1 = y0 + fastCos(an) * 12 * s;
          for (int o = 0; o < 2; o++) cvLine((int)x0 + o, (int)y0, (int)x1 + o, (int)y1, limCol(196, 130, 66, row)); cvFillRect((int)x1 - 1, (int)y1 - 2, 4, 5, limCol(255, 214, 90, row));
          if (a > 0.12f && q > 0.35f && q < 0.85f) { float z = (q - 0.35f) * 2; cvFillRect((int)(x1 - d * (4 + 12 * z)) + k % 2 * 3, (int)(y1 - 12 * z + 16 * z * z) - k % 3 * 2, 2, 2, limCol(150, 224, 255, (1 - z * 0.7f) * row)); }
        }
      }
      if (a > 0.46f) {                                         // 錦旗：先立在前面，衝到了就咬在嘴邊
        const float got = a > 0.70f ? 1.0f : 0.0f, m = min(1.0f, (a - 0.46f) * 12) * min(1.0f, (1.0f - a) * 14), px = got ? f.x + d * 27 * s : f.x + d * (27 * s + raceDx(0.70f) - raceDx(a)), py = f.y + 3 * s, tilt = got ? 0.35f * fastSin((a - 0.74f) * 62) : 0.0f;
        const float tx = px + d * fastSin(tilt) * 26, ty = py - fastCos(tilt) * 26; for (int o = 0; o < 2; o++) cvLine((int)(px - d * fastSin(tilt) * 8) + o, (int)(py + 8), (int)tx + o, (int)ty, limCol(214, 160, 84, m)); cvFillRect((int)tx - 1, (int)ty - 3, 4, 4, limCol(255, 226, 110, m));
        for (int k = 0; k < 20; k++) { int hh = 13 - k * 11 / 20, wy = (int)(fastSin(k * 0.5f - a * 70) * k * 0.14f); int X = (int)(tx - d * (k + 1)), Y = (int)ty + 1 + wy; cvFillRect(X, Y, 1, hh, limCol(228, 40, 48, m)); giPixel(X, Y, limCol(255, 214, 90, m)); giPixel(X, Y + hh - 1, limCol(255, 214, 90, m)); }
      }
      if (a > 0.71f) for (int k = 0; k < 16; k++) { float z = (a - 0.71f) * LIM_RACE_SEC; if (z > 1.4f) break; float an = -1.5708f + (k - 7.5f) * 0.17f, v = (36 + k * 13 % 26) * z; const RGB &c = C6[k % 5]; cvFillRect((int)(f.x + d * 20 * s + fastCos(an) * v), (int)(f.y - 14 + fastSin(an) * v + 42 * z * z), 2, 3, limCol(c.r, c.g, c.b, min(1.0f, (1.4f - z) * 2))); }
      } break;
    case SP_SKYLAMP: {                                         // 放天燈許願：燈火變亮，浮出「福」字，小天燈一盞盞升空，最後散成星光
      static const uint16_t W[11] = {0x2FE, 0x200, 0xF3E, 0x122, 0x33E, 0x700, 0xAFE, 0x292, 0x2FE, 0x292, 0x2FE};      // 福
      const float in = constrain((a - 0.10f) / 0.24f, 0.0f, 1.0f), up = in * in * (3 - 2 * in), out = constrain((a - 0.66f) / 0.34f, 0.0f, 1.0f); const int cx = fx, cy = (int)(f.y - 46 * up);
      for (int k = 0; k < 9; k++) {                            // 小天燈：左右輪流升上去
        float q = (a - 0.18f - k * 0.055f) * 1.5f; if (q <= 0 || q >= 1) continue; int side = k & 1 ? 1 : -1, X = fx + side * (26 + k * 17 % 46) + (int)(fastSin(q * 7 + k) * 4), Y = (int)(f.y + 34 - 118 * q); float m = min(1.0f, q * 8) * min(1.0f, (1 - q) * 4);
        drawMiniLamp(X, Y, m); glowDisc(X, Y, 9, {255, 140, 40}, 0.45f * m);
      }
      if (in > 0 && out <= 0) glowDisc(cx, cy, (int)(12 + 8 * up + 2 * fastSin(a * 60)), {255, 190, 60}, 0.55f * up);
      const uint16_t gold = limCol(255, 226, 110, min(1.0f, in * 3)), dark = limCol(150, 60, 20, min(1.0f, in * 3)); const int z = up < 0.45f ? 1 : 2;
      if (in > 0) for (int pass = (out > 0 ? 1 : 0); pass < 2; pass++) for (int r = 0; r < 11; r++) for (int c = 0; c < 12; c++) if (W[r] >> (11 - c) & 1) {
        int X = cx + (c - 6) * z, Y = cy + (r - 5) * z;
        if (out <= 0) { if (pass) cvFillRect(X, Y, z, z, gold); else cvFillRect(X - 1, Y - 1, z + 2, z + 2, dark); continue; }
        int h = r * 12 + c; float an = h * 2.4f, v = (18 + h * 29 % 44) * sqrtf(out), tw = 0.55f + 0.45f * fastSin(a * 70 + h); X += (int)(fastCos(an) * v); Y += (int)(fastSin(an) * v * 0.7f + 14 * out * out); uint16_t k = limCol(255, 226, 130, (1 - out) * 1.6f * tw);
        if (h % 3 == 0) { cvHLine(X - 2, Y, 5, k); cvVLine(X, Y - 2, 5, k); } else cvFillRect(X, Y, 2, 2, k);
      }
      } break;
    case SP_SNOW: {                                            // 捲起暴風雪、滾出雪球、頂出去，砸開成一大朵雪花
      const float d = limNow->dir, wind = min(1.0f, a * 7) * min(1.0f, max(0.0f, 0.62f - a) * 9);
      if (wind > 0) for (int k = 0; k < 22; k++) { float h = fmodf(k * 0.0455f + a * 2.2f, 1.0f), an = k * 2.4f + a * 34, r = (46 - 30 * h) * s, sn = fastSin(an); drawFlake(fx + (int)(fastCos(an) * r), fy + 28 - (int)(h * 62) + (int)(sn * 7), k % 4 ? 1 : 2, wind * (sn > 0 ? 1.0f : 0.5f)); }
      const float hx = f.x + d * 9 * s, hy = f.y - 32 * s; float ball = 13 * min(1.0f, max(0.0f, a - 0.08f) * 2.6f), fly = (a - 0.56f) / 0.22f, bx = hx, by = hy + 8 - ball * 0.6f;
      const float tx = snowX, ty = VIEW_Y1 - 14.0f;
      if (fly > 0) { bx = hx + (tx - hx) * fly; by = hy + (ty - hy) * fly * fly - 26 * fastSin(min(1.0f, fly) * 3.14159f); }
      if (fly < 1 && ball >= 2) {                              // 雪球：上面的凹痕跟著滾
        int R = (int)ball, X = (int)bx, Y = (int)by; fillDisc(X + 1, Y + 1, R, R, canvas.color565(150, 190, 232)); fillDisc(X - 1, Y - 1, R - 1, R - 1, canvas.color565(240, 249, 255));
        for (int k = 0; k < 5; k++) { float an = k * 1.2566f + d * a * 30, r = R * 0.55f; cvFillRect(X + (int)(fastCos(an) * r) - 1, Y + (int)(fastSin(an) * r) - 1, 3, 2, canvas.color565(186, 214, 242)); }
        if (fly > 0) for (int k = 1; k < 6; k++) drawFlake((int)(bx - d * k * 9), (int)(by - k * k * 0.9f * fly - k * 3 * fly), k & 1 ? 2 : 1, 1 - k * 0.15f);
      }
      float q = (a - 0.78f) / 0.22f; if (q <= 0) break;
      if (crabSnowT <= 0.0f) drawSnowPile((int)tx, (int)(17 * min(1.0f, q * 6)), (int)(7 * min(1.0f, q * 6) * min(1.0f, (1 - q) * 2.5f) + 0.5f));      // 沒砸中：在地上散開，慢慢化掉
      float r = 34 * sqrtf(q), m = min(1.0f, (1 - q) * 1.8f), rot = q * 0.5f; int X = (int)constrain(tx, VIEW_X0 + 36.0f, VIEW_X1 - 36.0f), Y = VIEW_Y1 - 12 - (int)(r * 1.25f); uint16_t c = limCol(236, 248, 255, m), c2 = limCol(130, 204, 255, m);
      for (int k = 0; k < 6; k++) {                            // 六角大雪花
        float cs = fastCos(k * 1.0471976f + rot), sn = fastSin(k * 1.0471976f + rot); int ex = X + (int)(cs * r), ey = Y + (int)(sn * r); cvLine(X, Y, ex, ey, c); cvLine(X + 1, Y, ex + 1, ey, c);
        for (int j = 1; j <= 2; j++) { float b = r * (j * 0.30f + 0.12f), w = r * (0.34f - j * 0.07f); int px = X + (int)(cs * b), py = Y + (int)(sn * b); for (int z = -1; z <= 1; z += 2) { float ca = fastCos(k * 1.0471976f + rot + z * 0.95f), sa = fastSin(k * 1.0471976f + rot + z * 0.95f); cvLine(px, py, px + (int)(ca * w), py + (int)(sa * w), c2); } }
        drawFlake(ex, ey, 2, m);
      }
      for (int k = 0; k < 16; k++) { float an = k * 0.3927f, rr = 52 * q + k % 3 * 5; drawFlake(X + (int)(fastCos(an) * rr), min(VIEW_Y1 - 2, Y + (int)(fastSin(an) * rr * 0.8f + 22 * q * q)), 1, m); }
      } break;
    case SP_ICE:                                              // 一股寒氣從嘴巴飛向前面的魚
      if (iceTarget >= 0) { const Fish &g = fishes[iceTarget]; float mx = f.x + limNow->dir * 22 * s, my = f.y + 1;
        for (int k = 0; k < 14; k++) { float q = a * 3.4f - k * 0.09f; if (q <= 0 || q >= 1) continue; float wv = fastSin(q * 9 + k * 1.7f) * 7 * q; int X = (int)(mx + (g.x - mx) * q), Y = (int)(my + (g.y - my) * q + wv); if (k % 3 == 0) drawFlake(X, Y, 2, 1.0f); else cvFillRect(X, Y, 2, 2, k & 1 ? limCol(120, 220, 255, 1) : limCol(230, 250, 255, 1)); } } break;
  }
}

void drawRareAura(const Fish &f, float t, bool layerFront) {
  if (!f.active || !isRareSpecies(f.species)) return;
  if (f.species == SP_DRAGON) { drawDragonAura(f, t, layerFront); return; }

  if (f.dying) {
    if (!layerFront) return;
    float p = f.dyingProgress, fade = max(0.0f, 1.0f - p);
    RGB c = getSpeciesThemeRGB(f.species, t);
    uint16_t ringCol  = canvas.color565((uint8_t)(c.r * fade), (uint8_t)(c.g * fade), (uint8_t)(c.b * fade));

    if (f.species == SP_SAKURA) {
      canvas.drawCircle((int)f.x, (int)f.y, (int)(10 + p * 36), ringCol);
    } else if (f.species == SP_BETTA) {
      canvas.drawCircle((int)f.x, (int)f.y, (int)(12 + p * 42), ringCol);
    }                                                     // 限定魚有自己的告別，看 drawFarewellScene
    return;
  }

  float s = getFishScale(f);

  if (f.species == SP_SAKURA) {
    drawStarRing3D(f.x, f.y, s, t, f.phase, -0.32f, 2.5f, 16, {255, 152, 212}, {255, 232, 248}, false, layerFront);
    return;
  }
  if (f.species == SP_BETTA) {
    drawStarRing3D(f.x, f.y, s, t, f.phase, -0.30f, 2.6f, 16, {255, 145, 205}, {92, 215, 255}, false, layerFront);
    return;
  }
  if (isLimitedSpecies(f.species)) drawLimitedFx(f, t, layerFront);
  if (f.species == SP_ICE) {
    drawStarRing3D(f.x, f.y, s, t, f.phase,        -0.34f,  2.5f, 14, {120, 228, 255}, {238, 252, 255}, false, layerFront);
    drawStarRing3D(f.x, f.y, s, t, f.phase + 1.5f,  0.34f, -2.1f, 14, {78,  188, 255}, {255, 255, 255}, false, layerFront);
    if (layerFront) {
      uint16_t iceGlow = canvas.color565(135, 234, 255);
      uint16_t iceCore = canvas.color565(242, 253, 255);
      for (int k = 0; k < 2; k++) {
        float sa = -t * 2.0f + f.phase + k * 3.14159f;
        drawSnowflake((int)(f.x + fastCos(sa) * 35.0f * s), (int)(f.y + fastSin(sa) * 19.0f * s), max(2, (int)(3.6f * s)), iceGlow);
      }
    }
  }
}

// ================= 四季節日限定頭飾皮膚（節日前 3 天 ～ 後 2 天） =================
bool isWithinHolidayWindow(const struct tm &now, int targetMonth, int targetDay) {
  struct tm cur = now;
  cur.tm_hour = 12; cur.tm_min = 0; cur.tm_sec = 0; cur.tm_isdst = -1;
  time_t curT = mktime(&cur);
  for (int dy = -1; dy <= 1; dy++) {
    struct tm tgt = {};
    tgt.tm_year  = now.tm_year + dy;
    tgt.tm_mon   = targetMonth - 1;
    tgt.tm_mday  = targetDay;
    tgt.tm_hour  = 12; tgt.tm_min = 0; tgt.tm_sec = 0; tgt.tm_isdst = -1;
    time_t tgtT  = mktime(&tgt);
    double diffDays = difftime(curT, tgtT) / 86400.0;
    if (diffDays >= -3.0 && diffDays <= 2.0) return true;
  }
  return false;
}

float bdHatK = 0.0f;                                       // 魚的生日帽大小：0 = 沒戴
bool bdayParty(); float bdayOut(); int bdayFly(); bool bdayCover(); void endBdayParty();
HolidaySkin getActiveHolidaySkin() {
  if (FORCE_HOLIDAY_TEST != SKIN_NONE) return FORCE_HOLIDAY_TEST;
  if (!timeSynced) return SKIN_NONE;

  static unsigned long lastCheckMs = 0;
  static HolidaySkin cached = SKIN_NONE;
  static bool initialized = false;
  unsigned long nowMs = millis();
  if (initialized && (nowMs - lastCheckMs < 10000UL)) return cached;
  lastCheckMs = nowMs;
  initialized = true;

  time_t nowSec = time(nullptr);
  if (nowSec < 1700000000L) { cached = SKIN_NONE; return cached; }
  struct tm ti;
  localtime_r(&nowSec, &ti);

  if (isWithinHolidayWindow(ti, 12, 25)) { cached = SKIN_XMAS; return cached; }
  if (isWithinHolidayWindow(ti, 1, 1))   { cached = SKIN_NEWYEAR; return cached; }

  // 農曆初一（2026~2030）
static const int cnyTable[9][3] = {
    {2027, 2,  6}, {2028, 1, 26}, {2029, 2, 13},
    {2030, 2,  3}, {2031, 1, 23}, {2032, 2, 11},
    {2033, 1, 31}, {2034, 2, 19}, {2035, 2,  8}
  };
  int curYear = ti.tm_year + 1900;
  for (int k = 0; k < 9; k++) {
    if (abs(curYear - cnyTable[k][0]) <= 1) {
      struct tm cur = ti;
      cur.tm_hour = 12; cur.tm_min = 0; cur.tm_sec = 0; cur.tm_isdst = -1;
      struct tm tgt = {};
      tgt.tm_year = cnyTable[k][0] - 1900;
      tgt.tm_mon  = cnyTable[k][1] - 1;
      tgt.tm_mday = cnyTable[k][2];
      tgt.tm_hour = 12; tgt.tm_min = 0; tgt.tm_sec = 0; tgt.tm_isdst = -1;
      double diffDays = difftime(mktime(&cur), mktime(&tgt)) / 86400.0;
      if (diffDays >= -3.0 && diffDays <= 2.0) { cached = SKIN_CNY; return cached; }
    }
  }

  { const uint8_t h = holidayForDate(ti); if (h == SP_SKYLAMP || h == SP_DRAGONBOAT || h == SP_EGGFISH) { cached = (h == SP_SKYLAMP) ? SKIN_LANTERN : (h == SP_DRAGONBOAT) ? SKIN_DRAGONBOAT : SKIN_EASTER; return cached; } }
  if (isWithinHolidayWindow(ti, 4, 4))   { cached = SKIN_SPRING; return cached; }
  if (isWithinHolidayWindow(ti, 7, 7))   { cached = SKIN_SUMMER; return cached; }
  static const int midAutumnTable[9][3] = {
    {2027, 9, 15}, {2028, 10, 3}, {2029, 9, 22},
    {2030, 9, 12}, {2031, 10, 1}, {2032, 9, 19},
    {2033, 9,  8}, {2034, 9, 27}, {2035, 9, 16}
  };
  for (int k = 0; k < 9; k++) {
    if (abs(curYear - midAutumnTable[k][0]) <= 1) {
      struct tm cur = ti;
      cur.tm_hour = 12; cur.tm_min = 0; cur.tm_sec = 0; cur.tm_isdst = -1;
      struct tm tgt = {};
      tgt.tm_year = midAutumnTable[k][0] - 1900;
      tgt.tm_mon  = midAutumnTable[k][1] - 1;
      tgt.tm_mday = midAutumnTable[k][2];
      tgt.tm_hour = 12; tgt.tm_min = 0; tgt.tm_sec = 0; tgt.tm_isdst = -1;
      double diffDays = difftime(mktime(&cur), mktime(&tgt)) / 86400.0;
      if (diffDays >= -3.0 && diffDays <= 2.0) { cached = SKIN_MIDAUTUMN; return cached; }
    }
  }
  if (isWithinHolidayWindow(ti, 10, 31)) { cached = SKIN_HALLOWEEN; return cached; }

  cached = SKIN_NONE;
  return cached;
}

// ================= 元宵、端午、復活節的裝飾圖（魚和背景共用；原點在底部中間，往上是負的） =================
struct HvArt {
  template <class B> static void disc(const B &b, int cx, int cy, int r, RGB c) { for (int y = -r; y <= r; y++) { const int w = (int)(sqrtf((float)(r * r + r - y * y)) + 0.01f); b(cx - w, cy + y, w * 2 + 1, 1, c); } }
  template <class B> static void oval(const B &b, int cx, int cy, int rx, int ry, RGB c) { for (int y = -ry; y <= ry; y++) { const float q = y / (ry + 0.5f); const int w = (int)(rx * sqrtf(1.0f - q * q) + 0.5f); b(cx - w, cy + y, w * 2 + 1, 1, c); } }
  // 粽子：竹葉包成三角形，綁著細繩；大一點的有笑臉
  template <class B> static void zongzi(const B &b, int cx, int by, int hw, int h) {
    const RGB ink = {20, 66, 34}, leaf = {66, 156, 70}, lit = {126, 208, 100}, dark = {38, 110, 52}, rope = {255, 232, 158};
    for (int pass = 0; pass < 2; pass++) for (int r = 0; r < h; r++) {
      const float q = r / (float)h; const int w = max(0, (int)(hw * (1.0f - q * (0.72f + 0.28f * q)) + 0.5f) - (r == 0 ? 2 : r == 1 ? 1 : 0)), y = by - 1 - r;
      if (!pass) { b(cx - w - 1, y - 1, w * 2 + 3, 3, ink); continue; }
      b(cx - w, y, w * 2 + 1, 1, leaf); if (w > 2) { b(cx - w, y, max(1, w * 2 / 3), 1, lit); b(cx + w - w / 3, y, max(1, w / 3), 1, dark); }
      const int s = (int)((q - 0.25f) * hw * 1.3f); if (hw > 6 && s < w && s > -w) b(cx + s, y, 1, 1, dark);      // 葉子的摺線
    }
    const int k = h * 58 / 100; const float q = k / (float)h; const int w = (int)(hw * (1.0f - q * (0.72f + 0.28f * q)) + 0.5f), t = hw > 14 ? 2 : 1; b(cx - w, by - 1 - k, w * 2 + 1, t, rope);
    if (hw > 8) { b(cx - 4, by - 3 - k, 3, 2, rope); b(cx + 2, by - 3 - k, 3, 2, rope); b(cx - 1, by - 2 - k, 3, 3, {232, 190, 96}); }
    else b(cx, by - 2 - k, 1, 3, rope);
    if (hw > 8) {                                          // 笑臉
      const int e = hw * 2 / 5, y = by - 1 - h * 34 / 100, z = hw > 14 ? 2 : 1; b(cx - e, y, z, z + 1, ink); b(cx + e - z + 1, y, z, z + 1, ink); b(cx - 1, y + 2, 3, 1, ink); b(cx - 2, y + 1, 1, 1, ink); b(cx + 2, y + 1, 1, 1, ink);
      b(cx - e - 2 * z, y + 2, 2 * z, 1, {255, 150, 150}); b(cx + e + z, y + 2, 2 * z, 1, {255, 150, 150});
    }
  }
  // 一碗湯圓：白、粉紅、黃三顆，會冒熱氣
  template <class B> static void bowl(const B &b, int cx, int by, int hw, float t) {
    const RGB ink = {92, 14, 24}, red = {226, 46, 52}, lit = {255, 118, 104}, gold = {255, 212, 74}; const int h = max(3, hw * 3 / 4), r = max(1, hw * 4 / 10), top = by - h;
    if (hw > 8) for (int k = 0; k < 9; k++) { const float u = fmodf(k / 9.0f + t * 0.4f, 1.0f); if (u < 0.85f) b(cx - hw / 2 + (k % 3) * hw / 2 + (int)(fastSin(u * 8.0f + k) * 2.0f), top - r * 2 - (int)(u * 14.0f), 1, 2, {196, 200, 216}); }
    static const RGB BC[3] = {{255, 250, 240}, {255, 164, 192}, {255, 226, 130}}; static const RGB BD[3] = {{196, 184, 196}, {206, 96, 132}, {206, 160, 64}};
    for (int k = 0; k < 3; k++) { const int i = k == 2 ? 1 : k * 2, x = cx + (i - 1) * (r * 2 - (r > 3 ? 1 : 0)) * 9 / 10, y = top - r / 2 - (i == 1 ? max(1, r / 2) : 0); disc(b, x, y, r + (r > 1), BD[i]); disc(b, x, y, r, BC[i]); if (r > 2) b(x - r / 2, y - r / 2, 2, 1, {255, 255, 255}); }
    for (int y = 0; y < h; y++) { const float q = y / (float)h; const int w = (int)(hw * sqrtf(1.0f - q * q * 0.78f) + 0.5f); b(cx - w - 1, top + y, w * 2 + 3, 1, ink); b(cx - w, top + y, w * 2 + 1, 1, red); if (w > 3) b(cx - w + 1, top + y, max(1, w / 3), 1, lit); }
    b(cx - hw - 1, top, hw * 2 + 3, hw > 8 ? 2 : 1, gold); if (hw > 5) { b(cx - hw / 3, by - 1, hw * 2 / 3 + 1, 1, gold); b(cx - 1, top + h / 2, 3, 1, gold); b(cx, top + h / 2 - 1, 1, 3, gold); }
  }
  // 彩蛋
  template <class B> static void egg(const B &b, int cx, int by, int rx, int ry, int k) {
    static const RGB A[4] = {{255, 158, 196}, {134, 208, 255}, {255, 226, 112}, {178, 236, 150}}, C[4] = {{255, 246, 190}, {255, 255, 255}, {255, 120, 120}, {250, 170, 226}};
    const int cy = by - ry - 1; for (int y = -ry - 1; y <= ry + 1; y++) { const float q = y / (ry + 1.5f), n = q < 0 ? 0.90f - 0.12f * q * q : 1.0f; const int w = (int)((rx + 1) * n * sqrtf(1.0f - q * q) + 0.5f); b(cx - w, cy + y, w * 2 + 1, 1, {118, 70, 104}); }
    for (int y = -ry; y <= ry; y++) { const float q = y / (ry + 0.5f), n = q < 0 ? 0.90f - 0.12f * q * q : 1.0f; const int w = (int)(rx * n * sqrtf(1.0f - q * q) + 0.5f); b(cx - w, cy + y, w * 2 + 1, 1, A[k & 3]);
      if (abs(y) <= max(1, ry / 4)) for (int x = -w; x <= w; x++) if (((x + 64 + (abs(y) & 1) * 2) & 3) < 2) b(cx + x, cy + y, 1, 1, C[k & 3]);
      if (ry > 4 && abs(abs(y) - ry * 2 / 3) == 0) for (int x = -w + 1; x < w; x += 3) b(cx + x, cy + y, 1, 1, {255, 255, 255}); }
    b(cx - rx / 2, cy - ry / 2, max(1, rx / 3), 1, {255, 255, 255});
  }
  // 蛋殼帽：破掉的彩蛋上半部，鋸齒邊；大一點的有小雞探出頭
  template <class B> static void shell(const B &b, int cx, int by, int hw, float t, bool chick) {
    const RGB ink = {118, 70, 104}, body = {255, 170, 204}, lit = {255, 212, 230}, band = {255, 236, 130}, blue = {126, 200, 255}; const int h = hw * 9 / 10 + 1, step = max(2, hw / 3);
    if (chick) { const int r = max(4, hw * 42 / 100), y = by - h - r * 6 / 10 + (int)(fastSin(t * 3.0f) * 1.4f); disc(b, cx, y, r + 1, {176, 112, 16}); disc(b, cx, y, r, {255, 222, 70}); b(cx - 1, y - r - 2, 1, 2, {255, 222, 70}); b(cx + 1, y - r - 3, 1, 3, {255, 222, 70});
      const int e = max(2, r / 2); b(cx - e, y - 1, 1 + (r > 6), 2, {50, 30, 20}); b(cx + e - (r > 6), y - 1, 1 + (r > 6), 2, {50, 30, 20}); b(cx - 1, y + 1, 3, 2, {255, 140, 40}); b(cx - e - 2, y + 2, 2, 1, {255, 160, 120}); b(cx + e + 1, y + 2, 2, 1, {255, 160, 120}); }
    for (int x = -hw - 1; x <= hw + 1; x++) {
      const float q = x / (hw + 1.5f); const int top = (int)(h * sqrtf(1.0f - q * q)), z = ((x + 60) / step) & 1 ? 0 : max(1, hw / 7), cut = chick && abs(x) < hw / 2 ? 2 + (((x + 60) >> 1) & 1) * 2 : 0;      // 上面被小雞頂破
      b(cx + x, by - top - 1 + cut, 1, max(1, top + 2 + z - cut), ink); if (abs(x) > hw || top < 2) continue;
      const int y0 = by - top + cut, n = top + z - cut; if (n < 1) continue; b(cx + x, y0, 1, n, x < -hw / 3 ? lit : body);
      const int yb = by - h * 45 / 100 + (((x + 60) / max(2, hw / 5)) & 1); if (yb > y0) b(cx + x, yb, 1, max(1, hw / 6), band);
      if (hw > 5 && ((x + 60) % 5) == 0 && by - h / 6 > y0) b(cx + x, by - h / 6, hw > 12 ? 2 : 1, hw > 12 ? 2 : 1, blue);
    }
  }
  // 花燈髮箍：兩顆小燈籠在彈簧上晃
  template <class B> static void lampBand(const B &b, int cx, int by, int hw, float t) {
    const RGB red = {232, 44, 50}, dark = {136, 14, 26}, gold = {255, 212, 74}, glow = {255, 236, 150}; const int r = hw > 14 ? 7 : max(3, hw * 36 / 100), H = hw > 14 ? 14 : hw * 8 / 10;
    for (int x = -hw - 1; x <= hw + 1; x++) { const int d = hw > 14 ? x * x * 9 / (hw * hw) : 0; b(cx + x, by - 3 + d, 1, hw > 14 ? 5 : 4, dark); if (abs(x) <= hw) { b(cx + x, by - 2 + d, 1, hw > 14 ? 3 : 2, red); if (x < 0) b(cx + x, by - 2 + d, 1, 1, {255, 120, 110}); } }
    for (int s = -1; s <= 1; s += 2) {
      const float sw = fastSin(t * 3.6f + s) * hw * 0.12f; const int x0 = cx + s * hw * 5 / 10; int x = x0;
      for (int k = 0; k <= H; k++) { x = x0 + (int)(s * k * 0.25f + sw * k / H); b(x + ((k >> 1) & 1), by - 3 - k, 1, 1, gold); }
      const int y = by - 3 - H - r; oval(b, x, y, r + 2, r + 1, dark); oval(b, x, y, r + 1, r, red); oval(b, x, y, r / 2, r, fastSin(t * 5.0f + s * 2) > -0.6f ? glow : gold); b(x - r / 2, y - r - 2, r / 2 * 2 + 1, 2, gold); b(x - r / 2, y + r, r / 2 * 2 + 1, 2, gold);
    }
  }
  // 兔子花燈（wheel = true，拖著輪子走）或真的小兔子
  template <class B> static void bunny(const B &b, int cx, int by, bool wheel, float t) {
    const bool on = fastSin(t * 3.0f) > -0.7f; const RGB fur = wheel ? (on ? RGB{255, 236, 176} : RGB{250, 214, 150}) : RGB{250, 248, 255}, edge = wheel ? RGB{206, 84, 70} : RGB{150, 144, 172}, pink = {255, 140, 164}; const int y = by - (wheel ? 3 : 0);
    for (int p = 0; p < 2; p++) { const RGB c = p ? fur : edge; const int o = 1 - p; oval(b, cx - 2, y - 6, 8 + o, 5 + o, c); oval(b, cx + 6, y - 12, 5 + o, 4 + o, c); oval(b, cx + 3, y - 20, 1 + o, 5 + o, c); oval(b, cx + 7, y - 20, 1 + o, 5 + o, c); disc(b, cx - 11, y - 7, 2 + o, c); }
    b(cx + 3, y - 23, 1, 6, pink); b(cx + 7, y - 23, 1, 6, pink); b(cx + 8, y - 13, 1, 2, {70, 30, 40}); b(cx + 11, y - 11, 1, 1, pink); b(cx + 6, y - 10, 2, 1, pink);
    if (wheel) { oval(b, cx - 2, y - 6, 4, 2, {255, 252, 220}); b(cx - 6, y - 4, 9, 1, {232, 90, 80}); for (int s = -1; s <= 1; s += 2) { disc(b, cx - 2 + s * 5, by - 2, 3, {120, 20, 30}); disc(b, cx - 2 + s * 5, by - 2, 1, {255, 212, 74}); } } else { b(cx - 7, y - 1, 5, 2, edge); b(cx + 2, y - 1, 5, 2, edge); }
  }
  // 天燈
  template <class B> static void skyLamp(const B &b, int cx, int by, int h, float t) {
    for (int k = 0; k < h; k++) { const float q = k / (float)h; const int w = (int)(h * (0.30f + 0.16f * q) * (q > 0.8f ? 1.0f - (q - 0.8f) * 1.6f : 1.0f) + 0.5f); b(cx - w - 1, by - k, w * 2 + 3, 1, {126, 40, 14}); b(cx - w, by - k, w * 2 + 1, 1, {255, (uint8_t)(226 - 116 * q), (uint8_t)(120 - 84 * q)}); }
    b(cx - 1, by - (fastSin(t * 9.0f + cx) > 0 ? 3 : 2), 3, 3, {255, 252, 200});
  }
  // 龍舟：往右划
  template <class B> static void boat(const B &b, int cx, int by, float t) {
    const RGB ink = {84, 14, 22}, red = {226, 44, 48}, gold = {255, 208, 66}, skin = {255, 206, 160}; static const RGB SH[4] = {{70, 150, 240}, {255, 214, 70}, {90, 200, 110}, {250, 130, 190}};
    const float st = t * 6.0f;
    for (int k = 0; k < 4; k++) { const int x = cx - 18 + k * 10 + (int)(fastSin(st) * 1.5f); b(x - 2, by - 12, 5, 6, SH[k]); disc(b, x, by - 15, 2, skin); b(x - 2, by - 18, 5, 2, {60, 34, 30}); b(x - 2, by - 16, 5, 1, red); }
    for (int y = 0; y < 7; y++) { const int a = 28 - y * y / 5; b(cx - a - 1, by - 7 + y, a * 2 + 3, 1, ink); b(cx - a, by - 7 + y, a * 2 + 1, 1, y < 2 ? gold : red); } b(cx - 20, by, 41, 1, ink);
    for (int k = 0; k < 11; k++) disc(b, cx - 24 + k * 5, by - 3, 1, k & 1 ? gold : RGB{255, 120, 90});
    for (int k = 0; k < 4; k++) { const float a = fastSin(st), c = fastCos(st); for (int j = 0; j < 12; j++) b(cx - 15 + k * 10 - (int)(a * j * 0.55f), by - 9 + j + (int)(c * 1.5f), 2, 1, j > 7 ? RGB{196, 130, 60} : RGB{236, 184, 104}); }
    for (int k = 0; k < 9; k++) { const int x = cx + 27 + k * 5 / 10, y = by - 7 - k; b(x - 1, y, 6, 1, ink); b(x, y, 4, 1, red); }      // 龍頭
    oval(b, cx + 36, by - 18, 7, 5, ink); oval(b, cx + 36, by - 18, 6, 4, red); b(cx + 40, by - 17, 4, 3, gold); b(cx + 39, by - 14, 4, 1, {255, 255, 255}); b(cx + 36, by - 20, 2, 2, {255, 255, 255}); b(cx + 37, by - 20, 1, 1, ink); b(cx + 31, by - 25, 2, 5, gold); b(cx + 34, by - 25, 2, 4, gold); for (int k = 0; k < 4; k++) b(cx + 28 - k, by - 18 + k * 3, 4, 2, gold);
    for (int k = 0; k < 9; k++) b(cx - 29 - k * 6 / 10, by - 7 - k, 4, 1, k > 5 ? gold : red); b(cx - 38, by - 17, 6, 2, gold); b(cx - 39, by - 20, 3, 3, gold);      // 龍尾
    for (int k = 0; k < 13; k++) { const int x = cx - 42 + k * 7 - (int)(t * 14.0f) % 7; b(x, by + 1 + (k & 1), 4, 1, {120, 206, 255}); b(x + 2, by + 4 - (k & 1), 3, 1, {58, 130, 214}); }
  }
  // 一束艾草，綁紅繩
  template <class B> static void mugwort(const B &b, int cx, int by, int h, float t) {
    for (int k = -2; k <= 2; k++) for (int j = 0; j < h; j++) { const float q = j / (float)h; const int x = cx + (int)(k * (1 + q * 4.2f) + fastSin(t * 1.4f + k) * q * 1.6f), y = by - j; b(x, y, 1, 1, {66, 130, 72}); if (j > h / 3 && (j + k * 2 + 8) % 4 == 0) { b(x - 3, y - 1, 3, 1, {140, 206, 130}); b(x + 1, y - 2, 3, 1, {96, 172, 102}); } }
    b(cx - 3, by - h / 3, 7, 3, {226, 40, 48}); b(cx - 5, by - h / 3 + 2, 2, 5, {226, 40, 48}); b(cx + 4, by - h / 3 + 2, 2, 4, {226, 40, 48}); b(cx - 1, by - h / 3, 2, 2, {255, 208, 66});
  }
  static void put(int x, int y, int w, int h, RGB c) { cvFillRect(x, y, w, h, canvas.color565(c.r, c.g, c.b)); }
};
// 慢慢升上去的天燈
void drawRisingLamps(int n, int y0, int y1, float t) {
  for (int k = 0; k < n; k++) { const float q = fmodf(t * 0.045f + k * 0.381f, 1.0f); const int s = 9 + k % 3 * 2; HvArt::skyLamp(HvArt::put, VIEW_X0 + 14 + (k * 67 % 97) * (VIEW_X1 - VIEW_X0 - 28) / 97 + (int)(fastSin(t * 0.9f + k * 1.9f) * 4.0f), y0 + (int)((y1 - y0) * q), s, t); }
}
void drawDragonBoatPass(int by, float t) {
  const int w = VIEW_X1 - VIEW_X0 + 110; HvArt::boat(HvArt::put, VIEW_X0 - 52 + (int)fmodf(t * 21.0f + w * 0.42f, (float)w), by + (int)(fastSin(t * 2.6f) * 1.5f), t);
}

void drawFishHolidaySkin(HolidaySkin skin, const FishHead &hd, float pix, float bright, float t) {
  if (skin == SKIN_NONE || bright <= 0.05f) return;
  const q16 sc = max(0.48f, pix * 0.55f), sn = hd.sn, cs = hd.cs, tilt = hd.tilt;
  q16 hx = hd.x, hy = hd.y + pix * 1.1f;                // 所有帽子往下貼緊魚頭
  const q16 bri = bright;
  auto col = [&](int r, int g, int b) { return canvas.color565((uint8_t)(r * bri), (uint8_t)(g * bri), (uint8_t)(b * bri)); };

  // 立體座標 → 畫面：a = 往前（魚嘴方向）、l = 往側邊。near > 0 表示在靠我們這一面
  auto px   = [&](q16 a, q16 l) { return a * sn - l * cs; };
  auto near = [&](q16 a, q16 l) { return a * cs + l * sn; };
  // 相對魚頭畫一塊；抬頭低頭時整塊跟著斜（同一直排的上下位移一樣，所以不會裂開）
  const bool flat = fabsf(tilt) < 0.04f;
  const int  t16 = tilt.v, b16 = (0.5f - hx * tilt).v;        // 斜度用整數算
  auto box = [&](q16 fx, q16 fy, q16 w, q16 h, uint16_t c) {
    q16 lean = -(fy + h * 0.5f) * tilt;
    int x0 = ifloor(hx + fx + lean + 0.5f), x1 = max(x0 + 1, ifloor(hx + fx + w + lean + 0.5f));
    int y0 = ifloor(hy + fy + 0.5f), hh = max(1, ifloor(hy + fy + h + 0.5f) - y0);
    if (flat) { cvFillRect(x0, y0, x1 - x0, hh, c); return; }
    for (int x = x0; x < x1; ) {
      int dy = (x * t16 + b16) >> 16, e = x + 1;
      while (e < x1 && ((e * t16 + b16) >> 16) == dy) e++;
      cvFillRect(x, y0 + dy, e - x, hh, c);
      x = e;
    }
  };
  auto oval = [&](q16 cx, q16 cy, q16 rx, q16 ry, uint16_t c) {
    int n = max(1, iround(ry * 2.0f));
    q16 h = ry * 2.0f / n;
    for (int k = 0; k < n; k++) {
      q16 q = (q16(k) + 0.5f) / n * 2.0f - 1.0f, w = rx * sqrtf(max(0.0f, 1.0f - q * q * 0.86f));
      box(cx - w, cy - ry + k * h, w * 2.0f, h, c);
    }
  };
  // 三角形：底邊中心 (bx, by)、底寬 w、尖端 (tx, ty)
  auto spike = [&](q16 bx, q16 by, q16 w, q16 tx, q16 ty, uint16_t c) {
    int n = max(2, iround(by - ty));
    for (int k = 0; k < n; k++) {
      q16 q = (q16(k) + 0.5f) / n, ww = max(1.0f, w * (1.0f - q));
      box(bx + (tx - bx) * q - ww * 0.5f, by - (by - ty) * (k + 1) / n, ww, (by - ty) / n, c);
    }
  };
  // 帽子上的寶石／扣環：正面和左右兩側各一個，轉到哪一面就看到哪一個
  auto gems = [&](q16 r, q16 y, q16 w, q16 h, uint16_t c) {
    static const int8_t AT[3][2] = {{1, 0}, {0, 1}, {0, -1}};
    for (int k = 0; k < 3; k++) {
      q16 v = near(AT[k][0], AT[k][1]);
      if (v < 0.25f) continue;
      q16 x = px(AT[k][0] * r, AT[k][1] * r), ww = max(1.0f, w * v);
      box(x - ww * 0.5f, y, ww, h, c);
    }
  };

  if (skin == SKIN_XMAS) {
    // 像素圓弧垂尾聖誕帽：每一格往左右疊出圓圓的厚度，絨球垂在腦後
    static const char* const GRID[8] = {
      ".....OOOOOO.....",
      "...OORRRHHRROO..",
      "..ORRRDDDRRRRRO.",
      "OOWWOORRRRRRRRRO",
      "OWWSWOOOWWWWWWW.",
      ".OOO..OWWWWWWWWO",
      "......OWWSSSSWWO",
      ".......OOOOOOOO."
    };
    uint16_t cO = col(48, 22, 26), cR = col(228, 38, 48), cH = col(255, 102, 96), cD = col(166, 22, 32), cW = col(252, 250, 255), cS = col(206, 214, 230);
    q16 p = pix * 0.7f, top = p * 1.5f - 9.0f * p, bob = roundf(fastSin(t * 4.5f) * 0.8f);
    bool  turned = (cs > 0.10f);
    auto shade = [&](char ch) { return (ch == 'O') ? cO : (ch == 'R') ? cR : (ch == 'H') ? cH : (ch == 'D') ? cD : (ch == 'W') ? cW : cS; };
    if (!turned) {                                          // 側面：同一排相鄰同色的格子合併成一塊再畫
      for (int r = 0; r < 8; r++)
        for (int c = 0; c < 16; ) {
          char ch = GRID[r][c];
          int  e = c + 1;
          while (e < 16 && GRID[r][e] == ch && !(e == 6 && r >= 4)) e++;                              // 絨球會晃，不能和帽子併在一起
          if (ch != '.') box((sn > 0.0f) ? q16(c - 12) * p : q16(12 - e) * p, top + r * p + ((c <= 5 && r >= 4) ? bob : 0.0f), (e - c) * p, p, shade(ch));
          c = e;
        }
      return;
    }
    static uint8_t puff[8][16];                             // 每一格往左右疊多厚，只在第一次算
    static bool    puffInit = false;
    if (!puffInit) {
      puffInit = true;
      for (int r = 0; r < 8; r++)
        for (int c = 0; c < 16; c++) {
          q16 rad = (c <= 5) ? 2.0f : (r >= 3) ? 5.0f : 2.4f + r * 1.0f, c0 = (c <= 5) ? 2.5f : (r >= 3) ? 11.0f : 9.0f;
          puff[r][c] = (uint8_t)(sqrtf(max(0.0f, rad * rad - (c - c0) * (c - c0))) + 0.5f);
        }
    }
    q16 w = p * (fabsf(sn) + cs), pcs = p * cs, psn = p * sn;
    for (int pass = 0; pass < 2; pass++)
      for (int c = 0; c < 16; c++) {                        // 由後腦畫到額頭：轉身時額頭離我們近
        q16 x = (q16(c) - 11.5f) * psn;
        for (int r = 0; r < 8; r++) {
          char ch = GRID[r][c];
          if (ch == '.' || ch == 'O') continue;
          q16 y = top + r * p + ((c <= 5 && r >= 4) ? bob : 0.0f), wide = w + (2 * puff[r][c]) * pcs;
          if (pass == 0) { box(x - wide * 0.5f - 1.0f, y - 1.0f, wide + 2.0f, p + 2.0f, cO); continue; }
          uint16_t base = (ch == 'W' || ch == 'S') ? cW : cR, cc = shade(ch);
          box(x - wide * 0.5f, y, wide, p, base);
          if (cc != base) box(x - ((sn >= 0.0f) ? puff[r][c] : -puff[r][c]) * pcs - w * 0.5f, y, w, p, cc);        // 摺痕、亮面只在側面那一層
        }
      }
  } else if (skin == SKIN_HORN) {
    // 一對分岔的小龍角：從頭頂往外張、往後彎；遠的那支比較暗、先畫，角身左上亮、右下暗，根部有一圈圈的節
    const q16 hs = sc * 1.6f; const int first = near(0.0f, 1.0f) <= near(0.0f, -1.0f) ? 1 : -1;
    static const q16 H[8][4] = {{0.4f, 1.3f, 0.0f, 3.0f}, {0.0f, 1.7f, 1.2f, 2.8f}, {-0.6f, 2.1f, 2.4f, 2.4f}, {-1.5f, 2.5f, 3.6f, 2.1f}, {-2.7f, 2.9f, 4.7f, 1.8f}, {-4.1f, 3.1f, 5.6f, 1.5f}, {-5.6f, 3.2f, 6.2f, 1.1f}, {-7.0f, 3.1f, 6.4f, 0.7f}};      // 往後、往外、往上、粗細
    static const q16 B[3][4] = {{0.2f, 2.8f, 3.6f, 1.3f}, {1.1f, 3.2f, 4.7f, 1.1f}, {1.7f, 3.4f, 5.9f, 0.7f}};      // 往前的小分岔
    for (int k = 0; k < 2; k++) {
      const q16 side = k ? -first : first; const float dim = k ? 1.0f : 1.0f - 0.30f * fabsf((float)sn);
      auto tone = [&](int r, int g, int b) { return col((int)(r * dim), (int)(g * dim), (int)(b * dim)); };
      const uint16_t e = tone(84, 44, 14), lit = tone(255, 255, 250), mid = tone(246, 210, 128), dark = tone(168, 104, 40), ring = tone(200, 142, 62);
      for (int pass = 0; pass < 2; pass++) for (int n = 0; n < 11; n++) {
        const q16 *p = n < 3 ? B[n] : H[10 - n]; const q16 l = p[1] * side, z = near(p[0], l);
        const q16 w = max(1.0f, p[3] * hs), x = (px(p[0], l) - z * sn * 0.50f) * hs, y = (z * 0.24f - p[2]) * hs - 1.0f, h = max(1.0f, 1.5f * hs);      // 從斜上方看：遠的那支高一點、往前一點
        if (!pass) { box(x - w * 0.5f - 1.0f, y - h * 0.5f - 1.0f, w + 2.0f, h + 2.0f, e); continue; }
        box(x - w * 0.5f, y - h * 0.5f, w, h, n >= 7 && (n & 1) ? ring : mid);
        if (w > 1.7f) { box(x + w * 0.5f - 1.0f, y - h * 0.5f, 1.0f, h, dark); box(x - w * 0.5f, y - h * 0.5f, 1.0f, h, lit); } else if (n > 2) box(x - w * 0.5f, y - h * 0.5f, w, 1.0f, lit);
      }
    }
  } else if (skin == SKIN_BDAY) {
    // 尖尖的派對帽：彩色斜條紋、頂上一顆毛球
    const q16 k = sc * q16(bdHatK), H = max(3.0f, 10.0f * k), W = 4.6f * k, y0 = -1.5f * k;
    const uint16_t c1 = col(255, 92, 140), c2 = col(255, 222, 84), c3 = col(92, 210, 255), rim = col(255, 255, 255);
    const int n = max(3, (int)(float)H);
    for (int r = 0; r < n; r++) { const q16 w = W * q16((float)(n - r) / n) + 0.5f; box(-w, y0 - q16((float)r) - 1.0f, w * 2.0f, 1.2f, r == 0 ? rim : (r / 2) % 3 == 0 ? c1 : (r / 2) % 3 == 1 ? c2 : c3); }
    box(-1.5f * k, y0 - H - 2.0f * k, max(1.0f, 3.0f * k), max(1.0f, 3.0f * k), c2); box(-0.5f, y0 - H - 2.0f * k, 1.0f, 1.0f, rim);
  } else if (skin == SKIN_NEWYEAR) {
    // 金色寶石皇冠：六個尖角圍成一圈，後面的比較暗
    uint16_t cGold = col(255, 212, 42), cGoldD = col(185, 132, 12), cBack = col(146, 100, 14), cGem1 = col(255, 58, 128), cGem2 = col(82, 238, 255);
    static const q16 RING[6][2] = {{0.87f, 0.5f}, {0.0f, 1.0f}, {-0.87f, 0.5f}, {-0.87f, -0.5f}, {0.0f, -1.0f}, {0.87f, -0.5f}};
    q16 r = 5.0f * sc, y0 = -max(2.0f, 2.0f * sc), hgt = max(3.0f, 5.5f * sc);
    for (int front = 0; front < 2; front++) {
      if (front) { box(-r, y0, r * 2.0f, max(2.0f, 2.2f * sc), cGold); box(-r, y0 + max(1.0f, 2.0f * sc), r * 2.0f, 1.0f, cGoldD); }
      for (int k = 0; k < 6; k++) {
        q16 v = near(RING[k][0], RING[k][1]);
        if ((v >= -0.05f) != (front == 1)) continue;
        q16 x = px(RING[k][0], RING[k][1]) * r * 0.74f, h = hgt + ((RING[k][0] == 0.0f) ? 1.0f : 0.0f);
        spike(x, y0 + 0.5f, r * 0.68f, x * 1.12f, y0 - h, front ? cGold : cBack);
        if (front && r >= 2.5f) box(x * 1.12f - 0.5f, y0 - h - 0.5f, 1.0f, 1.0f, cGem2);
      }
    }
    gems(r * 0.8f, y0, max(1.0f, 1.6f * sc), max(1.0f, 1.2f * sc), cGem1);
  } else if (skin == SKIN_CNY) {
    // 紅金立體雙層財神帽：帽身是圓筒，前後兩片金翅會跟著轉
    uint16_t cRed = col(224, 24, 34), cRedHi = col(255, 62, 68), cGold = col(255, 214, 48), cGoldH = col(255, 244, 168), cDark = col(130, 12, 20);
    q16 r = 5.0f * sc, bh = max(5.0f, 6.0f * sc), tr = 3.25f * sc, th = max(3.0f, 3.5f * sc), wing = 4.5f * sc, wh = max(2.0f, 2.6f * sc), wy = -bh * 0.5f - 1.0f;
    auto wingAt = [&](q16 side) {
      q16 xa = px(side * r * 0.9f, 0.0f), xb = px(side * (r + wing), 0.0f), x = min(xa, xb), w = max(1.5f, fabsf(xb - xa));
      box(x, wy, w, wh, cGold); box(x, wy, w, 1.0f, cGoldH);
      box((xb > xa) ? x + w - 1.0f : x, wy + wh - 1.0f, 1.0f, 1.0f, cRed);
    };
    wingAt(-1.0f);                                        // 後面那片先畫
    box(-tr, -bh - th + 1.0f, tr * 2.0f, th, cDark);
    box(-tr + 1.0f, -bh - th + 2.0f, tr * 2.0f - 2.0f, th - 1.0f, cRed);
    box(-tr + 1.0f, -bh - th + 2.0f, tr * 2.0f - 2.0f, 1.0f, cRedHi);
    box(-max(1.0f, sc) * 0.5f - 0.5f, -bh - th, max(1.0f, sc) + 1.0f, 2.0f, cGold);
    box(-r, -bh, r * 2.0f, bh, cDark);
    box(-r + 1.0f, -bh + 1.0f, r * 2.0f - 2.0f, bh - 1.0f, cRed);
    q16 trim = max(2.0f, roundf(sc));
    box(-r, -trim, r * 2.0f, trim, cGold); box(-r + 1.0f, -trim, r * 2.0f - 2.0f, 1.0f, cGoldH);
    gems(r * 0.8f, -bh + 1.0f, max(1.0f, 2.5f * sc), max(2.0f, 2.5f * sc), cGold);
    gems(r * 0.8f, -bh + 1.0f, 1.0f, 1.0f, cGoldH);
    if (cs < 0.5f || fabsf(sn) > 0.3f) wingAt(1.0f);      // 前面那片；正對我們時只剩薄薄一片，不畫才不會擋住寶石
  } else if (skin == SKIN_SPRING) {
    // 立體櫻花＋亮綠小葉：花是一團圓圓的，怎麼轉都看得到花；葉子在花的後面，會跟著轉
    uint16_t cOut = col(110, 24, 68), cEdge = col(255, 96, 168), cPetal = col(255, 182, 222), cCore = col(255, 232, 64), cLeaf = col(72, 218, 96), cLeafD = col(24, 112, 46);
    q16 fx = px(-1.0f * sc, 0.0f), fy = -max(3.0f, 4.8f * sc), lx = px(-5.8f * sc, 0.0f), ly = fy + 1.5f * sc;
    q16 lw = 1.8f + 1.2f * fabsf(sn), pr = max(1.0f, 2.0f * sc) + 0.5f;
    oval(lx, ly - cs * 2.0f * sc, lw * sc, max(1.0f, 1.8f * sc), cLeafD);
    oval(lx, ly - cs * 2.0f * sc, lw * 0.72f * sc, max(1.0f, 1.2f * sc), cLeaf);
    static const int8_t OFF[5][2] = {{0, -3}, {3, -1}, {2, 3}, {-2, 3}, {-3, -1}};
    for (int k = 0; k < 5; k++) oval(fx + OFF[k][0] * sc, fy + OFF[k][1] * sc, pr + 1.0f, pr + 1.0f, cOut);
    for (int k = 0; k < 5; k++) oval(fx + OFF[k][0] * sc, fy + OFF[k][1] * sc, pr, pr, (k & 1) ? cPetal : cEdge);
    oval(fx, fy, max(1.0f, 1.8f * sc), max(1.0f, 1.8f * sc), cCore);
    box(fx - 0.5f, fy - 0.5f, 1.0f, 1.0f, TFT_WHITE);
  } else if (skin == SKIN_SUMMER) {
    // 金框黑片墨鏡：左右各一片，戴在兩隻真的眼睛上；側面看到一片，正面看到兩片和中間的鼻樑
    uint16_t cGold = col(255, 214, 52), cLens = col(18, 22, 32), cGlint = col(235, 248, 255);
    hx = hd.eyeX; hy = hd.eyeY;
    q16 lw = max(2.0f, 5.5f * sc), lh = max(3.0f, 4.0f * sc), arm = 4.0f * sc;
    int   nearSide = (sn >= 0.0f) ? 1 : -1;
    if (cs > 0.35f) box(-hd.eyeHalf * cs, -1.0f, hd.eyeHalf * cs * 2.0f, 1.5f, cGold);                 // 鼻樑
    for (int k = 0; k < 2; k++) {                         // 先畫遠的那片
      int   side = k ? nearSide : -nearSide;
      q16 open = min(1.0f, (k ? 1.0f : -0.75f) * fabsf(sn) + 0.95f * cs);
      if (open < 0.2f) continue;
      q16 x = px(0.0f, side * hd.eyeHalf), w = max(1.0f, lw * open * (1.0f - 0.22f * cs));
      if (k && fabsf(sn) > 0.25f) { q16 ax = px(-arm - lw * 0.5f, side * hd.eyeHalf); box(min(ax, x), -1.0f, fabsf(ax - x), 1.0f, cGold); }   // 鏡腳往後掛
      box(x - w * 0.5f - 1.0f, -lh * 0.5f - 1.0f, w + 2.0f, lh + 2.0f, cGold);
      box(x - w * 0.5f, -lh * 0.5f, w, lh, cLens);
      if (w >= 2.0f) box(x - w * 0.5f + ((w > 2.5f) ? 1.0f : 0.0f), -lh * 0.5f, 1.0f, 1.0f, cGlint);
      if (w >= 4.0f) box(x - w * 0.5f + 2.0f, -lh * 0.5f + 1.0f, 1.0f, 1.0f, cGlint);
    }
  } else if (skin == SKIN_MIDAUTUMN) {
    // ★ 中秋節：魚鰭握著小棍子提紅金燈籠。燈籠是圓的，轉身時跟著棍子繞到前面，靠近我們時低一點，不會擋臉
    uint16_t cStick = col(186, 128, 56), cGold = col(255, 212, 48), cRed = col(232, 38, 42), cRedD = col(152, 16, 24), cGlow = col(255, 232, 118), cTass = col(255, 168, 32);
    q16 slope  = (fabsf(sn) > 0.05f) ? tilt / sn : 0.0f;          // 棍子順著身體的斜度
    q16 handA  = -6.0f * sc, tipA = 13.5f * sc, handY = 9.0f * sc;
    int   baseX  = iround(hx + px(handA, 0.0f)), baseY = iround(hy + handY + handA * slope);
    int   tipX   = iround(hx + px(tipA, 0.0f)),  tipY  = iround(hy + handY + tipA * slope + cs * 5.0f * sc);
    canvas.drawLine(baseX, baseY, tipX, tipY, cStick);
    canvas.drawLine(baseX, baseY + 1, tipX, tipY + 1, cStick);
    if (fabsf(sn) > 0.4f) cvFillRect(baseX - 1, baseY - 1, 2, 2, cGold);

    int   sway = iround(fastSin(t * 4.2f + hd.x * 0.05f) * 1.4f * sc);                            // 燈籠一直垂直往下掛
    int   lx = tipX + sway, ly = tipY + max(2, iround(2.5f * sc));
    canvas.drawLine(tipX, tipY, lx, ly, cGold);
    q16 flicker = 0.78f + 0.22f * fastSin(t * 9.5f + hd.y * 0.1f);
    int   rx = max(2, iround(3.6f * sc)), ry = max(2, iround(3.8f * sc)), cy = ly + ry;
    if (rx >= 3) canvas.drawCircle(lx, cy, max(rx, ry) + 2, col(120, 78, 18));
    canvas.fillEllipse(lx, cy, rx, ry, cRedD);
    canvas.fillEllipse(lx, cy, max(1, rx - 1), max(1, ry - 1), cRed);
    canvas.fillEllipse(lx, cy, max(1, rx - 2), max(1, ry - 1), cGlow);
    giPixel(lx, cy, col((int)(255 * flicker), (int)(242 * flicker), (int)(168 * flicker)));
    int capW = max(3, rx), tassLen = max(2, iround(3.5f * sc));
    cvFillRect(lx - capW / 2, ly - 1, capW, 2, cGold);
    cvFillRect(lx - capW / 2, cy + ry - 1, capW, 2, cGold);
    canvas.drawLine(lx, cy + ry + 1, lx + sway, cy + ry + tassLen, cTass);
    giPixel(lx + sway, cy + ry + tassLen, cRed);
  } else if (skin == SKIN_HALLOWEEN) {
    // 紫黑橘帶女巫帽：帽簷和帽身是圓的，尖端往腦後彎
    uint16_t cHat = col(58, 24, 96), cHatL = col(92, 46, 140), cDark = col(28, 12, 48), cBand = col(255, 132, 24), cBuck = col(255, 224, 72);
    q16 brim = 6.5f * sc, hB = max(2.0f, 2.0f * sc), r = 3.75f * sc, tipX = px(-3.5f * sc, 0.0f), tipY = -9.5f * sc;
    box(-brim, -hB, brim * 2.0f, hB, cDark);
    box(-brim + 1.0f, -hB, brim * 2.0f - 2.0f, 1.0f, cHat);
    spike(0.0f, -hB, r * 2.0f, tipX, tipY, cDark);
    spike(-0.5f, -hB, r * 2.0f - 1.5f, tipX - 0.5f, tipY, cHat);
    spike(-r * 0.45f, -hB, r * 0.5f, tipX - 0.5f, tipY + 2.0f, cHatL);
    box(-r + 0.5f, -hB - max(1.0f, 1.2f * sc), r * 2.0f - 1.0f, max(1.0f, 1.2f * sc), cBand);
    gems(r * 0.8f, -hB - 2.0f * max(1.0f, sc * 0.8f), max(1.5f, 1.8f * sc), max(2.0f, 1.8f * sc), cBuck);
  } else if (skin >= SKIN_LANTERN) {                              // 元宵：一碗湯圓；端午：粽子；復活節：彩蛋殼
    auto put = [&](int x, int y, int w, int h, RGB c) { box(q16(x), q16(y), q16(w), q16(h), col(c.r, c.g, c.b)); };
    const int k = iround(sc * 6.6f);
    if      (skin == SKIN_LANTERN)    HvArt::bowl(put, 0, 0, max(4, k), t);
    else if (skin == SKIN_DRAGONBOAT) HvArt::zongzi(put, 0, 1, max(4, k), max(7, k * 13 / 8));
    else                              HvArt::shell(put, 0, 0, max(4, k), t, false);
  }
}

// ================= 精修寶石像素魚繪製（美化・流暢・2.5D 景深版） =================
void drawUnifiedPixelFish(const Fish &f, float t) {
  if (!f.active) return;
  if (f.species == SP_DRAGON) { drawDragon(f, t, 1.0f - 0.28f * deadK); return; }
  q16 ageR    = getAgeRatio(f);
  int   stage   = getLifeStage(f);
  q16 s       = getFishScale(f);
  q16 hungryT = getHungryT(f);
  q16 bright  = 1.0f - 0.28f * deadK;
  if (bright <= 0.03f) return;

  RGB body = f.body, fin = f.fin, stripe = f.stripe, accent = body;
  const uint8_t sp = f.species; const bool lim = (sp > SP_DRAGON);   // 數字顏色只有限定魚和鯊魚有
  const char *const *SX = fishSprite(sp);
  if (f.species == SP_BETTA)          accent = (f.variant == 0) ? RGB{125, 165, 255} : RGB{238, 128, 222};
  else if (f.species == SP_BUTTERFLY) accent = {42, 75, 115};

  auto jc = [&](RGB c) { return toJewelColor(c, q16(0), hungryT, bright); };      // 老了不變淺，變淺只代表餓

  // ★顏色每條魚只算一次：背／中／腹 三層
  q16 grown = constrain((ageR - 0.04f) / 0.18f, 0.0f, 1.0f);   // 小時候花紋很淡
  RGB   mark  = {(uint8_t)(body.r + (stripe.r - body.r) * grown), (uint8_t)(body.g + (stripe.g - body.g) * grown), (uint8_t)(body.b + (stripe.b - body.b) * grown)};
  RGB base[6] = { tintQ(body, 0.62f, 0), body, tintQ(body, 0.85f, 85), tintQ(body, 0.88f, 62),
                  mark, accent };          // d b h l s a
  uint16_t pal[3][6];
  for (int i = 0; i < 6; i++) {
    pal[0][i] = jc(tintQ(base[i], 0.82f, 0));
    pal[1][i] = jc(base[i]);
    pal[2][i] = jc(tintQ(base[i], 1.05f, 30));
  }
  uint16_t colOut   = jc(tintQ(body, 0.30f, 0));
  uint16_t colFin   = jc(fin);
  uint16_t colRay   = jc(tintQ(fin, 0.68f, 0));
  uint16_t colTip   = jc(tintQ(fin, 0.90f, 60));
  uint16_t colGlint = jc(tintQ(body, 0.55f, 125));
  uint16_t colEyeW  = canvas.color565((uint8_t)(255 * bright), (uint8_t)(255 * bright), (uint8_t)(255 * bright));
  uint16_t colEyeK  = (sp == SP_ICE) ? canvas.color565(12, 42, 88) : lim ? canvas.color565(8, 8, 16) : TFT_BLACK;
  uint16_t digit[2][9];
  if (lim) { float g = 0.5f + 0.5f * fastSin(t * 4); for (int i = 0; i < 9; i++) { RGB c = LIM_DIGIT[sp - SP_SKELETON][i]; if (hungryT > 0.01f) c = hungryRGB(c, hungryT.f()); if (sp == SP_SKYLAMP && (i == 4 || i == 7)) { c.g = (uint8_t)(c.g - 30 + 60 * g); c.b = (uint8_t)(max(0, c.b - 20) + 60 * g); }   // 燈紙忽明忽暗
    float m = bright.f(); digit[0][i] = limCol(c.r, c.g, c.b, m * 0.9f); digit[1][i] = limCol(c.r, c.g, c.b, m); } }
  if (f.dying || f.corpse) colEyeK = colEyeW;
  if (yawnK > 0.5f) colEyeK = colEyeW = pal[0][0];        // 打哈欠瞇起眼睛

  // 用位元遮罩找外框
  uint32_t solid[FISH_H + 2] = {0};
  const bool young = (ageR < 0.24f);
  const int  finGrow = (int)(ageR * 42.0f);
  auto isFin = [&](char q) { return q == 'f' || q == 't' || (f.species == SP_BETTA && q == 'a'); };
  for (int r = 0; r < FISH_H; r++) {
    for (int c = 0; c < FISH_W; c++) {
      char ch = SX[r][c];
      if (ch == '.') continue;
      if (young && c >= 9 && isFin(ch)) {                  // 還沒長齊的鰭：離身體越遠的越晚長出來
        int above = 99, below = 99;                        // 上面、下面最近的身體離幾格
        for (int q = 0; q < FISH_H; q++) {
          char cq = SX[q][c];
          if (cq == '.' || isFin(cq)) continue;
          if (q < r) above = r - q; else if (below == 99) below = q - r;
        }
        int away = (above < 99 && below < 99) ? 0          // 夾在身體中間：一直都在，不會破洞
                   : (min(above, below) < 99) ? min(above, below) : abs(r - 8) - 2;   // 這一欄沒有身體：中間先長，尾巴才接得住
        if (min(away, 9) > finGrow) continue;
      }
      solid[r + 1] |= (1UL << c);
    }
  }

  if (young) {                                             // 還沒跟身體或尾巴連起來的碎片先不畫
    uint32_t keep[FISH_H + 2] = {0};
    for (int r = 1; r <= FISH_H; r++)
      for (int c = 0; c < FISH_W; c++)
        if (solid[r] & (1UL << c)) { char q = SX[r - 1][c]; if (c < 5 || !isFin(q)) keep[r] |= (1UL << c); }
    for (int pass = 0; pass < 12; pass++) {
      bool more = false;
      for (int r = 1; r <= FISH_H; r++) {
        uint32_t m = keep[r - 1] | keep[r] | keep[r + 1];
        m = (m | (m << 1) | (m >> 1)) & solid[r];
        if (m & ~keep[r]) { keep[r] |= m; more = true; }
      }
      if (!more) break;
    }
    for (int r = 1; r <= FISH_H; r++) solid[r] = keep[r];
  }

  q16 pix      = 2.0f * s;                               // 跟著年齡一點一點變大
  q16 absTurn  = fastSin(q16(min(1.0f, fabsf(f.turnScale)) * 1.5707f));   // 像真的在轉圈：側面停留久、正面一閃而過
  q16 xComp    = 0.28f + 0.72f * absTurn;
  q16 turnBend = 1.0f - absTurn;
  q16 pixX     = pix * xComp;
  bool  flipX    = (f.turnScale < 0.0f), flipY = f.dying || f.corpse;
  const q16 pixY = pix * q16(rollK);
  int   originY  = (int)(f.y - (FISH_H * pixY) * 0.5f);
  bool  longVeil = (f.species == SP_BETTA || f.species == SP_SAKURA);
  int   tail     = longVeil ? 10 : 7;
  const bool still = f.sleeping && napK <= 0.0f; const float awake = 1.0f - napK;
  q16 swimAmp  = (still ? 0.55f : (longVeil ? 3.4f : 2.5f) * (0.45f + 0.75f * f.effort) * awake + 1.0f * napK) * s; // 用力時擺幅大，滑行時收小
  q16 headBob  = (!f.dying && !still) ? fastSin(qAng(f.tailPhase) + 1.2f) * 0.65f * awake * s : q16(0);

  const q16 live = 1.0f - limStill; swimAmp = swimAmp * live; headBob = headBob * live;
  const q16 X = f.x, tp = qAng(f.tailPhase), tpFin = qAng(f.tailPhase * 1.35f), eff = f.effort;
  const q16 whip = fastSin(qAng(f.tailPhase * 1.4f)) * turnBend * 2.5f * s;
  int colX[FISH_W], colW[FISH_W], colDy[FISH_W];
  int finUp[FISH_W], finDn[FISH_W]; // 上／下鰭擺動，每欄只算一次
  bool  alive  = !f.dying && !f.corpse;
  q16 slope  = alive ? f.pitch * absTurn : q16(0); // 往上游抬頭、往下游低頭
  // 尾巴左右擺時，從側面看會一縮一伸：由頭往尾累加每一欄的寬度
  q16 edgeX[FISH_W + 1]; const q16 squash = 0.40f - 0.22f * napK;
  edgeX[FISH_W] = FISH_W * pixX * 0.5f;
  for (int col = FISH_W - 1; col >= 0; col--) {
    q16 k = 1.0f;
    if (alive && !still && col < 13) {
      q16 sw = fastSin(tp - col * q16(0.20f));
      k = 1.0f - live * squash * (0.35f + 0.65f * eff) * (13 - col) * q16(1.0f / 13.0f) * sw * sw;
    }
    edgeX[col] = edgeX[col + 1] - pixX * k;
  }
  for (int col = 0; col < FISH_W; col++) {
    int xa = ifloor(X + (flipX ? -edgeX[col + 1] : edgeX[col])), xb = ifloor(X + (flipX ? -edgeX[col] : edgeX[col + 1]));
    colX[col] = xa;
    colW[col] = max(1, xb - xa);
    finUp[col] = finDn[col] = 0;
    if (!f.dying && !still && col >= 9) {
      q16 finSway = live * fastSin(tpFin + col * q16(0.42f));
      finUp[col] = (int)(finSway * -1.1f);
      finDn[col] = (int)(finSway *  1.1f);
    }
    if (f.dying || f.corpse) {
      colDy[col] = 0;
    } else {
      // 真實游動波浪：從魚頭傳向魚尾，中段柔順微彎、尾鰭大幅擺動＋轉身甩尾
      q16 fromHead = (FISH_W - 1 - col) * q16(1.0f / (FISH_W - 1));
      q16 env      = 0.06f + 0.94f * fromHead * fromHead;
      q16 wave     = fastSin(tp - col * q16(0.34f)) * env * swimAmp;
      q16 turnWhip = (col <= tail + 3)
                         ? whip * (1.0f - q16(col) / (tail + 4))
                         : q16(0);
      colDy[col] = ifloor(wave + turnWhip + headBob * (1.0f - fromHead) + (edgeX[col] + edgeX[col + 1]) * 0.5f * slope + 0.5f);
    }
  }
  float boneX[7] = {0}, boneY[7] = {0}; const bool bones = limSplit > 0.0f && sp == SP_SKELETON; auto boneOf = [](int col) { return col >= 18 ? 6 : col < 6 ? 0 : 1 + (col - 6) / 3; };
  if (bones) { for (int g = 0; g < 7; g++) bonePos(g, limSplit, boneX[g], boneY[g]); for (int col = 0; col < FISH_W; col++) { int g = boneOf(col); colX[col] += ifloor(boneX[g] * (flipX ? -1 : 1) + 0.5f); colDy[col] += ifloor(boneY[g] + 0.5f); } }      // 骨頭一節一節散開
  int rowY[FISH_H + 1];
  for (int r = 0; r <= FISH_H; r++) rowY[r] = originY + (int)(r * pixY);

  // 轉身中：sprite stacking，身體左右疊出厚度再整條轉過去，正面看得到兩隻眼睛，不是壓扁的側面
  const bool bk = f.turnBack;                                 // 背對我們轉過去
  bool    stacked = alive && (fabsf(f.turnScale) < 0.97f || fabsf(f.spine[7] - f.turnScale) > 0.03f);
  uint8_t thick[FISH_H][FISH_W];
  const int h2pix = (int)(pix * 256.0f);
  int16_t tailSq[FISH_W] = {0};                               // 尾鰭朝中線收多少（256 = 收成一點）
  auto tailDy = [&](int row, int col) { return ((8 - row) * tailSq[col] * h2pix) >> 16; };
  uint8_t faceK[FISH_W] = {0};                                // 每一欄轉到正面多少（0 = 側面、32 = 正面）
  int     zStep256[FISH_W];                                   // 每一欄往側邊疊的距離；正負代表哪一側離我們近
  if (stacked) {
    static const uint8_t THICK10[FISH_W] = {0, 0, 0, 0, 0, 0, 4, 8, 12, 17, 22, 27, 31, 34, 36, 37, 37, 36, 35, 33, 30, 26, 21, 15, 9, 4, 0, 0}; // 每一欄半邊厚度（0.1 格）
    // 橢圓截面的厚度比例，只在第一次算好（開根號在這顆晶片上很慢）
    static uint16_t roundTab[FISH_H][FISH_H];
    if (roundTab[0][0] == 0)
      for (int a = 0; a < FISH_H; a++)
        for (int b = 0; b < FISH_H; b++) { float q = b / (a + 1.4f); roundTab[a][b] = (uint16_t)(sqrtf(max(0.0f, 1.0f - q * q)) * 65535.0f); }
    // 游著轉彎：每一欄照自己那一節的朝向，一欄接一欄串起來。轉向我們這邊的部分比較近，畫低一點，看得出是繞一個彎
    const int PIVOT = 14, HEAD_COL = 20;
    q16 colSn[FISH_W], spineX[FISH_W + 1], near = 0.0f, nearAt[FISH_W], nearMid = 0.0f;
    for (int col = 0; col < FISH_W; col++) {
      q16 seg = ((sp == SP_SKYLAMP || sp == SP_EGGFISH) && col >= 6 ? 0 : max(0, HEAD_COL - col)) * q16(6.99f / HEAD_COL);
      int   k   = (int)seg;
      q16 th  = (q16(f.spine[k]) + (q16(f.spine[k + 1]) - q16(f.spine[k])) * (seg - k)) * 1.5707963f, sn = fastSin(th), cs = fastCos(th), ca = cs;
      if (bk) cs = -cs;
      colSn[col]    = sn;
      if (col < tail) {
        colSn[col]  = constrain(sn * 2.2f, q16(-1), q16(1));
        q16 e = 1.0f - fabsf(colSn[col]);
        tailSq[col] = (int16_t)(e * min(tail - col, 4) * 38.0f);
      }
      nearAt[col]   = near;
      if (col == PIVOT) nearMid = near;
      near += cs * pix * 0.24f;
      zStep256[col] = (int)(cs * pix * 256.0f) * ((sn >= 0.0f) ? -1 : 1);
      colW[col]     = max(1, (int)(pix * (fabsf(sn) + ca) + 0.5f));
      faceK[col]    = (uint8_t)constrain((int)(ca * 52.0f) - 4, 0, 32);
    }
    spineX[PIVOT] = edgeX[PIVOT] / xComp * colSn[PIVOT];
    for (int col = PIVOT; col < FISH_W; col++)  spineX[col + 1] = spineX[col] + (edgeX[col + 1] - edgeX[col]) / xComp * colSn[col];
    for (int col = PIVOT - 1; col >= 0; col--) spineX[col] = spineX[col + 1] - (edgeX[col + 1] - edgeX[col]) / xComp * colSn[col];
    for (int col = 0; col < FISH_W; col++) {
      int r0 = FISH_H, r1 = -1;
      for (int r = 0; r < FISH_H; r++) {
        char ch = SX[r][col];
        thick[r][col] = 0;
        if (ch == '.' || ch == 'f' || ch == 't' || !(solid[r + 1] & (1UL << col)) || limThick(sp, r, col) == 0) continue;
        r0 = min(r0, r); r1 = r;
      }
      int span = r1 - r0;
      for (int r = r0; r <= r1; r++) {
        char ch = SX[r][col];
        int lt = limThick(sp, r, col);
        if (ch == '.' || ch == 'f' || ch == 't' || lt == 0) continue;
        thick[r][col] = (uint8_t)((THICK10[col] * (roundTab[span][abs(2 * r - r0 - r1)] + 1UL) + 327680UL) / 655360UL);
        thick[r][col] = (lt >= 100) ? lt - 100 : min((int)thick[r][col], lt);
      }
      if (sp != SP_SKYLAMP && sp != SP_EGGFISH) {
        // 斜著游時的高低差要照轉身後的位置算；照原本的身長算，還朝著後面的尾巴會被拉成一條直線
        q16 flat = (edgeX[col] + edgeX[col + 1]) * 0.5f, now = (spineX[col] + spineX[col + 1]) * 0.5f;
        colDy[col] += ifloor(nearAt[col] - nearMid + ((flipX ? -now : now) - flat) * slope + 0.5f);
      }
      colX[col] = ifloor(X + (spineX[col] + spineX[col + 1]) * 0.5f - colW[col] * 0.5f + 0.5f);
      if (bones) colX[col] += ifloor(q16(boneX[boneOf(col)]) * colSn[col] + 0.5f);
    }
    if (!bones) for (int c = tail - 1, lim = max(1, (int)pix); c >= 0; c--) {      // 尾巴一欄接一欄，高低不能差太多，不然尾尖會斷開
      colDy[c] = constrain(colDy[c], colDy[c + 1] - lim, colDy[c + 1] + lim);
      tailSq[c] = max((int)tailSq[c], tailSq[c + 1] - 24); tailSq[c] = min((int)tailSq[c], tailSq[c + 1] + 40);
    }
    if (!bones) for (int c = 0; c + 1 < FISH_W; c++) {           // 相鄰兩欄之間不能有空隙，不然會露出一條黑色直縫
      if (colX[c] + colW[c] < colX[c + 1]) colW[c] = colX[c + 1] - colX[c];
      else if (colX[c + 1] + colW[c + 1] < colX[c]) colW[c + 1] = colX[c] - colX[c + 1];
    }
  }

  // 彩蛋魚、孔明燈魚的身體是一個圓的立體：轉身時外形不變，花紋和臉沿著表面繞過去
  const bool rnd = stacked && (sp == SP_EGGFISH || sp == SP_SKYLAMP);
  uint32_t bodyM[FISH_H] = {0};
  int16_t  rTab[64], rX[FISH_H], rW[FISH_H], rDy[FISH_W]; int8_t rDyX[128]; const int rMid = ifloor(X);
  int8_t   rA[FISH_H], rB[FISH_H];
  if (rnd) {
    const float hd = f.spine[0], th = hd * 1.5707963f, sn = fastSin(th), cs = max(0.0f, fastCos(th)), turnA = (1.0f - hd) * 1.5707963f, P = pix.f();
    for (int k = 0; k < 64; k++) {                              // 畫面上的位置 → 離鼻子多遠；正面時臉收小一點，才不會攤成一大片
      static float ac[64]; if (ac[0] == 0.0f) for (int q = 0; q < 64; q++) ac[q] = acosf((2 * q + 1) / 64.0f - 1.0f);
      rTab[k] = (int16_t)(fastCos(min(3.14159f, bk ? min(ac[k] + turnA, 6.28318f - ac[k] - turnA) : fabsf(ac[k] - turnA) * (1.0f + 0.55f * cs))) * 256.0f);
    }
    const int midDy = colDy[14]; for (int c = 0; c < FISH_W; c++) rDy[c] = midDy + (int)((colDy[c] - midDy) * fabsf(sn));
    for (int u = 0; u < 128; u++) rDyX[u] = (int8_t)rDy[constrain((int)(FISH_W * 0.5f + (flipX ? 64 - u : u - 64) / P), 6, FISH_W - 1)];
    for (int r = 0; r < FISH_H; r++) {
      rA[r] = 99; rB[r] = -1;
      for (int c = 6; c < FISH_W; c++) if (SX[r][c] != '.' && SX[r][c] != 'f') { bodyM[r] |= 1UL << c; rA[r] = min((int)rA[r], c); rB[r] = c; }
      if (rB[r] < 0) continue;
      const float L = edgeX[rA[r]].f() / xComp.f(), Q = edgeX[rB[r] + 1].f() / xComp.f(), v = (r - 8) / 7.0f, along = (Q - L) * 0.5f, side = sp == SP_EGGFISH ? 8.0f * P * sqrtf(1.0f - v * v) : along;
      const float half = sqrtf(along * along * sn * sn + side * side * cs * cs), cx = X.f() + (L + Q) * 0.5f * sn;
      rX[r] = ifloor(cx - half + 0.5f); rW[r] = max(1, ifloor(cx + half + 0.5f) - rX[r]);
    }
  }
  // 把一列切成一段一段（同一格花紋一段）：fn(x, 寬, 第幾欄, 高低)
  auto roundRow = [&](int r, auto fn) {
    if (!bodyM[r]) return;
    if (sp == SP_SKYLAMP && r >= 14) {                          // 燈口的火和鐵圈：從哪邊看都一樣
      int w0 = max(1, iround(pix)), x0 = rX[13] + rW[13] / 2 - 7 * w0; for (int c = 6; c < FISH_W; c++) if (bodyM[r] & (1UL << c)) fn(x0 + (c - 7) * w0, w0, c, (int)rDy[14]);
      return;
    }
    const int W = rW[r], a = rA[r], b = rB[r], mid = (a + b + 1) * 128, hw = b + 1 - a; int from = 0, cur = -1, dotC = -1, baseC = 13;
    float cell = 0, off = 0;
    if (sp == SP_EGGFISH) {                                     // 蛋上的點和格子：每一格大小固定，轉身時整排滑過去，正面也整整齊齊
      for (int c = 12; c < 15; c++) { int q = c == 14 ? 12 : c + 1, z = c == 12 ? 14 : c - 1; if (SX[r][c] != SX[r][q] && SX[r][q] == SX[r][z]) { dotC = c; baseC = q; } }
      const float hd = f.spine[0]; cell = 1.0f / pix.f(); off = 600.5f - (dotC + 0.5f - mid / 256.0f) * hd - (r == 8 ? 3.0f : 4.5f) * (1.0f - hd) * (bk ? -1.0f : 1.0f);
    }
    for (int x = 0; x <= W; x++) {
      int c = (x == W) ? -2 : constrain((mid + rTab[(2 * x + 1) * 32 / W] * hw / 2) >> 8, a, b);
      if (sp == SP_SKYLAMP && c == b && (r == 7 || r == 8) && fabsf(f.spine[0]) < 0.75f) c = 19;      // 正面看是兩點腮紅，不連成一條
      if (c >= 0) {
        const int dy = rDyX[constrain(rX[r] + x - rMid + 64, 0, 127)];
        if (sp == SP_EGGFISH && c < 18 && SX[r][c] != 'b') { c = baseC; if (dotC >= 0) { float i = (x + 0.5f - W * 0.5f) * cell + off; int k = (int)i; if (k % 3 == 0) c = dotC; } }
        c = c * 256 + dy + 128;
      }
      if (c == cur) continue;
      if (cur >= 0) fn(rX[r] + from, x - from, cur >> 8, (cur & 255) - 128);
      cur = c; from = x;
    }
  };

  // 財神帽的兩片帽翅：從帽子左右兩邊伸出去，跟著魚轉身；遠的先畫、近的後畫
  auto hatWing = [&](bool nearSide) {
    float th = f.turnScale * 1.5707963f, sn = fastSin(th), cs = max(0.0f, fastCos(th)) * (bk ? -1.0f : 1.0f), P = pix.f(), side = ((sn >= 0) == nearSide) ? 1.0f : -1.0f;
    float hx = 0, hy = rowY[3] + P * 0.6f, dn = flipY ? 1.0f : -1.0f; for (int c = 14; c < 19; c++) { hx += (colX[c] + colW[c] * 0.5f) * 0.2f; hy += colDy[c] * 0.2f; }
    if (flipY) hy = rowY[FISH_H - 4] + P * 0.4f;
    for (int pass = 0; pass < 2; pass++) for (int k = 0; k <= 12; k++) {
      float q = k / 12.0f, L = (2.2f + 6.0f * q) * P, x = hx - side * cs * L, y = hy + side * sn * L * 0.20f + dn * q * q * P * 0.8f + (alive ? fastSin(t * 5) * q * P * 0.3f : 0.0f), h = (q > 0.72f ? 2.3f : 1.2f) * P;
      int xa = ifloor(x - P * 0.5f + 0.5f), ya = ifloor(y - h * 0.5f + 0.5f), wi = max(1, (int)(P + 0.5f)), hi = max(1, (int)(h + 0.5f));
      if (!pass) cvFillRect(xa - 1, ya - 1, wi + 2, hi + 2, colOut); else cvFillRect(xa, ya, wi, hi, q > 0.72f ? limCol(255, 232, 120, bright.f()) : limCol(255, 196, 40, bright.f()));
    }
  };
  // 同一欄裡上下相連、厚度一樣的格子併成一塊：fn(第幾欄, 往兩邊多寬, 上緣, 高)
  auto colRuns = [&](const uint32_t *M, bool sway, auto fn) {
    uint32_t any = 0; for (int r = 0; r < FISH_H; r++) any |= M[r];
    for (int col = 0; any; col++, any >>= 1) if (any & 1) {
      int y0 = 0, y1 = -9999, d0 = -1;
      for (int r = 0; r < FISH_H; r++) {
        if (!(M[r] >> col & 1)) continue;
        const char ch = SX[r][col]; const int dx = stacked ? abs(thick[r][col] * zStep256[col]) >> 8 : 0, y = rowY[r] + tailDy(r, col) + colDy[col] + (sway && (ch == 'f' || ch == 't') ? (r < 9 ? finUp[col] : finDn[col]) : 0), h = max(1, rowY[r + 1] - rowY[r]);
        if (y != y1 || dx != d0) { if (d0 >= 0) fn(col, d0, y0, y1 - y0); y0 = y; d0 = dx; }
        y1 = y + h;
      }
      if (d0 >= 0) fn(col, d0, y0, y1 - y0);
    }
  };
  if (sp == SP_FORTUNE) hatWing(false);
  // 限定魚身體外圍的光：骷髏魚蓋在霧上面，其他只畫在空的地方
  if (lim && alive) {
    RGB gc; float amp = 0.0f; int R = limGlow(sp, t, gc, amp); bool over = (sp == SP_SKELETON);
    for (int n = 0; n < R; n++) {
      int g = over ? R - n : n + 1, ex = g + 1; uint16_t c = limCol(gc.r, gc.g, gc.b, amp * (1.05f - g / (float)(R + 1)));
      uint32_t M[FISH_H];
      for (int row = 0; row < FISH_H; row++) {
        uint32_t m = solid[row + 1]; if (!stacked) m &= ~(solid[row] & solid[row + 2] & (m << 1) & (m >> 1));
        if (rnd) { const int h = max(1, rowY[row + 1] - rowY[row]); m &= ~bodyM[row]; roundRow(row, [&](int x, int w, int, int dy) { backBox(x - ex + 1, rowY[row] + dy - ex, w + ex * 2 - 2, h + ex * 2, c); backBox(x - ex, rowY[row] + dy - ex + 1, w + ex * 2, h + ex * 2 - 2, c); }); }
        M[row] = m;
      }
      colRuns(M, false, [&](int col, int dx, int y, int h) {
        const int x = colX[col] - dx - ex, w = colW[col] + dx * 2 + ex * 2; y -= ex;
        if (over) { cvFillRect(x + 1, y, w - 2, h + ex * 2, c); cvFillRect(x, y + 1, w, h + ex * 2 - 2, c); } else { backBox(x + 1, y, w - 2, h + ex * 2, c); backBox(x, y + 1, w, h + ex * 2 - 2, c); }
      });
    }
  }

  // 彩蛋魚打開自己：上半邊蛋殼以尾巴那側為軸掀起來
  const bool lidOn = limLid > 0.0f && sp == SP_EGGFISH && !stacked;
  auto lidDy = [&](int r, int c) { return (lidOn && r <= 6 && c >= 6) ? -(int)(limLid * ((c - 6) * 0.62f + 1.0f) * pix.f()) : 0; };

  // 準備離開的光：順著身體的形狀往外暈開
  if (byeK > 0.02f) {
    uint32_t M[FISH_H]; for (int row = 0; row < FISH_H; row++) M[row] = solid[row + 1];
    glowBegin(colX[12], rowY[7]); colRuns(M, true, [&](int col, int dx, int y, int h) { glowAdd(colX[col] - dx, y, colW[col] + dx * 2, h); }); glowDraw(byeK);
  }

  // 外框
  if (stacked) {
    uint32_t M[FISH_H];
    for (int row = 0; row < FISH_H; row++) {
      M[row] = solid[row + 1];
      if (rnd) { const int h = max(1, rowY[row + 1] - rowY[row]); M[row] &= ~bodyM[row]; roundRow(row, [&](int x, int w, int, int dy) { cvFillRect(x - 1, rowY[row] + dy - 1, w + 2, h + 2, colOut); }); }
    }
    colRuns(M, true, [&](int col, int dx, int y, int h) { cvFillRect(colX[col] - dx - 1, y - 1, colW[col] + dx * 2 + 2, h + 2, colOut); });
  }
  const bool outRuns = !stacked && !flipY && !lidOn;
  if (outRuns) {
    uint32_t M[FISH_H]; for (int row = 0; row < FISH_H; row++) { const uint32_t m = solid[row + 1]; M[row] = m & ~(solid[row] & solid[row + 2] & (m << 1) & (m >> 1)); }
    colRuns(M, true, [&](int col, int, int y, int h) { cvFillRect(colX[col] - 1, y - 1, colW[col] + 2, h + 2, colOut); });
  }
  for (int row = 0; row < FISH_H && !stacked && !outRuns; row++) {
    uint32_t m = solid[row + 1];
    uint32_t edge = m & ~(solid[row] & solid[row + 2] & (m << 1) & (m >> 1));
    int dr = flipY ? (FISH_H - 1 - row) : row;
    int h = max(1, rowY[dr + 1] - rowY[dr]);
    for (int col = 0; edge; col++, edge >>= 1) {
      if (edge & 1) {
        char ch = SX[row][col];
        int finDy = (ch == 'f' || ch == 't') ? ((row < 9) ? finUp[col] : finDn[col]) : 0;
        cvFillRect(colX[col] - 1, rowY[dr] + colDy[col] + finDy + lidDy(row, col) - 1, colW[col] + 2, h + 2, colOut);
      }
    }
  }

  // 本體（迴圈內只做整數運算）
  int glint = (int)(t * 70.0f + f.phase * 45.0f) % 350;
  int tick  = (int)(t * 10.0f);
  int eyeSumX = 0, eyeSumY = 0, eyeCnt = 0;
  auto paintCell = [&](int row, int col) {
      int band = (row < 6) ? 0 : ((row < 10) ? 1 : 2);
      int dr = flipY ? (FISH_H - 1 - row) : row;
      int h = max(1, rowY[dr + 1] - rowY[dr]);
      char ch = SX[row][col];
      uint16_t color;
      int idx = -1;
      switch (ch) {
        case 'd': idx = 0; break;
        case 'b': idx = 1; break;
        case 'h': idx = 2; break;
        case 'l': idx = 3; break;
        case 's': idx = 4; break;
        case 'a': idx = 5; break;
        case 'f': color = ((col + row * 2) % 4 == 0) ? colRay : colFin; break;
        case 't': color = ((col * 2 + row + 1000 - tick) % 14 < 2) ? colGlint : colTip; break;
        case 'w': color = colEyeW; break;
        case 'k': color = colEyeK; break;
        default:  if (!lim || ch < '1' || ch > '9') return; color = digit[band > 0][ch - '1']; break;
      }
      if (idx >= 0) color = (abs(col * 5 + row * 3 - glint) < 6) ? colGlint : pal[band][idx];
      if (stacked && color == colGlint && idx >= 0) color = mix565(color, pal[band][1], min(32, faceK[col] * 3));      // 掃過的反光：轉身時同樣淡掉
      else if (stacked && idx == 0) color = mix565(color, pal[band][1], faceK[col]);      // 嘴尖和背上的深色格：正面看會被拉成一條條橫線，所以跟著轉身融進身體
      else if (stacked && ((idx == 4 && sp != SP_SHARK) || (idx == 5 && sp == SP_BUTTERFLY)) && thick[row][col] > 0) color = mix565(color, pal[band][1], min(32, faceK[col] * 3));      // 直條紋、冰裂紋：轉過去時會碎成一截截細直線，所以漸漸淡掉，轉回來再浮現
      int finDy = (ch == 'f' || ch == 't') ? ((row < 9) ? finUp[col] : finDn[col]) : 0;
      int py = rowY[dr] + (stacked ? tailDy(row, col) : 0) + colDy[col] + finDy + lidDy(row, col);
      int top = py, bot = py + h;
      if (finDy != 0) {                                         // 鰭擺開時，和旁邊不跟著動的那一格之間要補滿，不然會露出一條縫
        int nr = (finDy > 0) ? row - 1 : row + 1;
        if (nr >= 0 && nr < FISH_H && (solid[nr + 1] & (1UL << col))) {
          char nc = SX[nr][col];
          bool together = (nc == 'f' || nc == 't') && ((nr < 9) == (row < 9));
          if (!together) { if (finDy > 0) top -= finDy; else bot -= finDy; }
        }
      }
      if (stacked && thick[row][col] > 0) {                     // 由遠到近一層一層疊；最外面兩層是側臉的圖案，中間是身體本色
        int      n = thick[row][col], ew = (sp == SP_SKYLAMP && ch == 'k') ? 1 : 0;
        uint16_t inner = (ch == 'w' || ch == 'k' || ch == 's' || ch == 'a' || (lim && ch >= '1' && ch <= '9' && sp != SP_SKELETON && sp != SP_FORTUNE && sp != SP_DRAGONBOAT && sp != SP_EGGFISH && sp != SP_SKYLAMP && sp != SP_SANTA && sp != SP_NIAN)) ? pal[band][1] : color;
        int      za = (-n * zStep256[col]) >> 8, zb = (n * zStep256[col]) >> 8;
        if (inner == color) {                                   // 每一層都相連，同色的一次塗完（畫出來和一層層塗一樣）
          cvFillRect(colX[col] + min(za, zb), top, colW[col] + abs(zb - za), bot - top, color);
        } else {
          int ia = ((1 + ew - n) * zStep256[col]) >> 8, ib = ((n - 1 - ew) * zStep256[col]) >> 8;
          cvFillRect(colX[col] + za, top, colW[col], bot - top, color);
          if (ew) { int zs = zStep256[col] >> 8; cvFillRect(colX[col] + min(za, za + zs), top, colW[col] + abs(zs), bot - top, color); cvFillRect(colX[col] + min(zb, zb - zs), top, colW[col] + abs(zs), bot - top, color); }
          cvFillRect(colX[col] + min(ia, ib), top, colW[col] + abs(ib - ia), bot - top, inner);
          cvFillRect(colX[col] + zb, top, colW[col], bot - top, color);
        }
      } else {
        cvFillRect(colX[col], top, colW[col], bot - top, color);
      }

      if (ch == 'w' || ch == 'k') { // 累加眼睛像素中心
        eyeSumX += colX[col] + colW[col] / 2;
        eyeSumY += py + h / 2;
        eyeCnt++;
      }
  };
  if (stacked) {                                                // 頭朝我們轉過來：先畫尾巴、最後畫頭
    // 背鰭、腹鰭長在頭的後面：先畫，讓頭擋住，正面看才不會變成一條直線壓在額頭上（霓虹燈魚和鯊魚的 f 是身體側面的花紋和胸鰭，不算）
    const bool finFirst = sp != SP_TETRA && sp != SP_SHARK;
    auto isOuter = [&](int row, int col) { char ch = SX[row][col]; return finFirst && (ch == 'f' || ch == 't'); };
    auto paintAll = [&]() {
    for (int pass = finFirst ? 0 : 1; pass < 2; pass++)
      for (int col = 0; col < FISH_W; col++)
        for (int row = 0; row < FISH_H; row++) if ((solid[row + 1] & ~bodyM[row] & (1UL << col)) && isOuter(row, col) == (pass == 0)) paintCell(row, col);
    };
    if (!bk || rnd) paintAll(); else {                          // 往後轉：頭最遠先畫，尾巴最近最後畫
      for (int col = FISH_W - 1; col >= tail; col--) for (int row = 0; row < FISH_H; row++) if ((solid[row + 1] & (1UL << col)) && isOuter(row, col)) paintCell(row, col);
      for (int col = FISH_W - 1; col >= 0; col--) for (int row = 0; row < FISH_H; row++) if ((solid[row + 1] & (1UL << col)) && (col < tail || !isOuter(row, col))) paintCell(row, col);
    }
    if (rnd) for (int row = 0; row < FISH_H; row++) {             // 尾巴在後面，圓身體最後蓋上去
      int h = max(1, rowY[row + 1] - rowY[row]), band = (row < 6) ? 0 : ((row < 10) ? 1 : 2);
      roundRow(row, [&](int x, int w, int col, int dy) { char ch = SX[row][col]; if (ch == '.') return; cvFillRect(x, rowY[row] + dy, w, h, ch == 'w' ? colEyeW : ch == 'k' ? colEyeK : ch >= '1' && ch <= '9' ? digit[band > 0][ch - '1'] : (abs(col * 5 + row * 3 - glint) < 6) ? colGlint : pal[band][1]); });
    }
    if (rnd && bk) paintAll();                                  // 圓身體往後轉：尾巴在前面
  } else {
    for (int row = 0; row < FISH_H; row++) {
      uint32_t m = solid[row + 1];
      if (lidOn && row == 7) drawEggSurprise(colX[15], rowY[7] + colDy[15], (int)(8.0f * pix.f()), limLid, limLidA, flipX);
      for (int col = 0; m; col++, m >>= 1) if (m & 1) paintCell(row, col);
    }
  }

  if (sp == SP_FORTUNE) hatWing(true);

  // 四季節日限定頭飾皮膚（自動對準真實眼睛位置）；限定魚有自己的打扮，不戴
  const int me = drawIdx; const float horn = me >= 0 ? min(1.0f, min(gateHorn[me] * 0.7f, (GATE_HORN_SEC - gateHorn[me]) * 3.0f)) : 0.0f;
  if (yawnK > 0.1f && !stacked) {                         // 打哈欠：嘴尖張開一個洞
    int c = FISH_W - 1, r0 = 99, r1 = 0; auto in = [&](int r, int k) { return SX[r][k] != '.' && SX[r][k] != 'f'; };
    for (; c > 14; c--) { for (int r = 4; r < FISH_H - 3; r++) if (in(r, c)) { r0 = min(r0, r); r1 = r; } if (r0 < 99) break; }
    const int mx = colX[c - 1] + colW[c - 1] / 2 + (flipX ? -1 : 1), my = (rowY[r0] + rowY[r1 + 1]) / 2 + colDy[c - 1], w = max(2, (int)(1.1f * pix.f() + 0.5f)), h = max(1, (int)(1.7f * pix.f() * yawnK + 0.5f));
    cvFillRect(mx - w - 1, my - h, w * 2 + 3, h * 2 + 1, colOut); cvFillRect(mx - w, my - h - 1, w * 2 + 1, h * 2 + 3, colOut);
    cvFillRect(mx - w, my - h, w * 2 + 1, h * 2 + 1, canvas.color565(84, 12, 26)); if (h > 1) cvFillRect(mx - w + 1, my + h / 2, w * 2 - 1, h - h / 2, canvas.color565(236, 104, 116));
  }
  if (!f.dying && !f.corpse && (horn > 0.03f || (sp != SP_ICE && !lim))) {
    HolidaySkin hSkin = horn > 0.03f ? SKIN_HORN : bdHatK > 0.0f ? SKIN_BDAY : getActiveHolidaySkin();
    if (hSkin != SKIN_NONE) {
      int realEyeX = (eyeCnt > 0) ? (eyeSumX / eyeCnt) : colX[20];
      int realEyeY = (eyeCnt > 0) ? (eyeSumY / eyeCnt) : (rowY[7] + colDy[20]);
      FishHead hd;
      hd.x  = colX[19] + colW[19] * 0.5f; hd.y = rowY[4] + colDy[19];
      hd.eyeX = realEyeX; hd.eyeY = realEyeY;
      hd.sn = flipX ? -1.0f : 1.0f; hd.cs = 0.0f; hd.eyeHalf = 0.0f;
      if (stacked) {                                              // 轉身中：裝飾品跟著頭轉，墨鏡貼在兩側的眼睛上
        float th = f.turnScale * 1.5707963f;
        hd.sn = fastSin(th); hd.cs = max(0.0f, fastCos(th)) * (bk ? -1.0f : 1.0f);
        hd.eyeHalf = 3.4f * pix.f();
      }
      hd.tilt = slope.f() * hd.sn;
      drawFishHolidaySkin(hSkin, hd, pix.f() * (hSkin == SKIN_HORN ? horn : 1.0f), bright.f(), t);
    }
  }
}

// ================= 藍紫奶油黃發光水母繪製（無縫觸手＋同步呼吸收縮） =================
static inline uint16_t mixHalf(uint16_t a, uint16_t b) { return ((a & 0xF7DE) >> 1) + ((b & 0xF7DE) >> 1); }
// 半透明畫一點：看得到後面的水草和魚
static inline void cvGlass(int x, int y, uint16_t c, bool thick) {
  if (!inView(x, y)) return;
  uint16_t m = mixHalf(c, swap565(canvasBuf[y * SCREEN_W + x]));
  cvPixel(x, y, thick ? mixHalf(c, m) : m);
}

// 水母：半透明傘帽＋花瓣紋＋波浪裙邊，下面拖著荷葉邊口腕和長短不一的觸手
void drawPixelJellyfish(float xf, float yf, float pulsePhase, float leanf, float t) {
  const q16 x = xf, y = yf, lean = leanf, p1 = qAng(t * 2.6f), p2 = qAng(t * 2.2f), p3 = qAng(t * 3.0f), p4 = qAng(t * 1.8f);
  q16 sq = q16(0.5f) + 0.5f * fastSin(qAng(pulsePhase));            // 0 = 張開, 1 = 收縮
  q16 R = 10.4f - 2.8f * sq, H = 7.6f + 2.6f * sq;
  int   ih = iround(H), rimY = iround(y + 3.0f), topY = rimY - ih;

  uint16_t cRim   = canvas.color565(206, 244, 255), cTop  = canvas.color565(122, 132, 255), cMid  = canvas.color565(188, 122, 250);
  uint16_t cLow   = canvas.color565(255, 140, 214), cRib  = canvas.color565(104, 84, 214),  cCore = canvas.color565(255, 226, 170);
  uint16_t cCoreD = canvas.color565(255, 150, 186), cThin = canvas.color565(98, 198, 255),  cThinD = canvas.color565(62, 112, 226);
  uint16_t cArm   = canvas.color565(255, 188, 232), cArmD = canvas.color565(206, 112, 236);

  // 1. 細長觸手：張開時散開，收縮時併攏、往後拖長；一顆光點沿著觸手往下流
  static const uint8_t thinLen[5] = {12, 18, 15, 20, 13};
  for (int k = 0; k < 5; k++) {
    int len = (int)(thinLen[k] * (0.92f + 0.16f * sq)), glow = (int)(t * 13.0f + k * 11.0f) % 36;
    q16 base = x + (k - 2) * R * 0.42f;
    int prev = iround(base);
    for (int i = 0; i < len; i++) {
      q16 q = q16(i) / len;
      q16 wave = fastSin(p1 - i * 0.23f + k * 1.7f) * (0.3f + 2.4f * q);
      int px = iround(base + wave - lean * i * 0.35f - (k - 2) * sq * q * 1.4f), py = rimY + i;
      int d = abs(i - glow);
      uint16_t c = (d == 0) ? TFT_WHITE : ((d <= 2) ? cRim : ((q < 0.5f) ? cThin : cThinD));
      for (int xx = min(prev, px); xx <= max(prev, px); xx++) cvGlass(xx, py, c, d <= 2 || q < 0.7f);
      prev = px;
    }
  }

  // 2. 三條荷葉邊口腕：中間厚、兩側邊緣起伏
  for (int k = 0; k < 3; k++) {
    int len = (k == 1) ? 14 : 10;
    q16 base = x + (k - 1) * R * 0.30f;
    for (int i = 0; i < len; i++) {
      q16 q = q16(i) / len;
      q16 cx = base + fastSin(p2 - i * 0.30f + k * 2.1f) * (0.4f + 1.7f * q) - lean * i * 0.3f;
      q16 w  = (1.4f + 0.7f * fastSin(q16(i * 1.25f) - p3 + k)) * (1.0f - q * 0.75f);
      int xa = iround(cx - w), xb = iround(cx + w);
      for (int xx = xa; xx <= xb; xx++) cvGlass(xx, rimY + i, (xx == xa || xx == xb) ? cArm : ((q < 0.3f) ? cCore : cArmD), true);
    }
  }

  // 3. 半透明傘帽
  for (int r = 0; r <= ih; r++) {
    q16 v = q16(r) / ih, up = 1.0f - v;
    q16 half = R * sqrtf(max(q16(0), 1.0f - up * up)) - ((v > 0.75f) ? (v - 0.75f) * 5.0f * sq : 0.0f);
    int ihw = max(2, iround(half)), cx = iround(x + lean * (ih - r) * 0.45f), yy = topY + r;
    int rib1 = (int)(half * 0.36f), rib2 = (int)(half * 0.72f);
    uint16_t c = (v < 0.35f) ? cTop : ((v < 0.72f) ? cMid : cLow);
    for (int dx = -ihw; dx <= ihw; dx++) {
      int ad = abs(dx);
      if (r == 0 || ad == ihw)                                       cvPixel(cx + dx, yy, cRim);
      else if (r > 2 && (ad == rib1 || ad == rib2))                  cvGlass(cx + dx, yy, cRib, true);
      else if (r > 1 && r < ih * 0.5f && dx < -rib1 && ad > ihw - 3) cvPixel(cx + dx, yy, cRim);   // 左上反光
      else                                                           cvGlass(cx + dx, yy, c, true);
    }
  }

  // 4. 傘帽裡發亮的花瓣
  int py = topY + (int)(ih * 0.56f), bright = (sq > 0.6f);
  for (int k = -1; k <= 1; k++) {
    int px = iround(x + k * R * 0.46f + lean * 2.0f);
    cvFillRect(px - 1, py - 1, 3, 3, cCoreD);
    cvFillRect(px, py - 1, 1, 2, cCore);
    if (bright) cvPixel(px, py - 1, TFT_WHITE);
  }
  // 頂端小斑點
  cvPixel((int)(x + lean * 3.0f) + 2, topY + 2, cRim); cvPixel((int)(x + lean * 2.0f) + 5, topY + 4, cRim);

  // 5. 波浪裙邊
  q16 rimHalf = R - 1.25f * sq;
  for (int dx = -(int)rimHalf; dx <= (int)rimHalf; dx++) {
    q16 a = fastSin(dx * (6.2831853f * 2.5f) / (rimHalf * 2.0f) + p4);
    int   h = 1 + (int)(1.0f + a * 0.95f);
    for (int k = 0; k < h; k++) cvPixel(iround(x) + dx, rimY + 1 + k, (k == h - 1) ? cRim : cLow);
  }
}

// ================= Zzz / 碎草葉 / 小螃蟹 / 卵 / 愛心 / 飼料 =================
void drawPixelZ(int x, int y, int sz, uint16_t col) {
  int w = (sz == 0) ? 4 : 6, h = (sz == 0) ? 5 : 7;
  cvHLine(x, y, w, col);
  cvHLine(x, y + h - 1, w, col);
  canvas.drawLine(x + w - 1, y + 1, x, y + h - 2, col);
}
void drawZzzs() {
  for (int i = 0; i < MAX_ZZZ; i++) {
    if (!zzzs[i].active) continue;
    float a = min(1.0f, zzzs[i].life / zzzs[i].maxLife * 2.2f);      // 前半段保持清楚，後半段才淡出
    drawPixelZ((int)zzzs[i].x, (int)zzzs[i].y, zzzs[i].sz, canvas.color565((uint8_t)(185 * a), (uint8_t)(230 * a), (uint8_t)(255 * a)));
  }
}
void drawAngryMarks(float t) {
  for (int i = 0; i < MAX_ANGRY; i++) {
    if (!angryMarks[i].active) continue;
    float a = constrain(angryMarks[i].life / 14.0f, 0.0f, 1.0f);
    int jx = iround(fastSin(t * 36.0f + i * 2.1f) * 1.2f);
    int jy = iround(fastCos(t * 31.0f + i * 1.7f) * 1.2f);
    int cx = (int)angryMarks[i].x + jx;
    int cy = (int)angryMarks[i].y + jy;

    uint16_t cDark = canvas.color565((uint8_t)(135 * a), (uint8_t)(12 * a),  (uint8_t)(24 * a));
    uint16_t cRed  = canvas.color565((uint8_t)(255 * a), (uint8_t)(42 * a),  (uint8_t)(54 * a));
    uint16_t cHi   = canvas.color565((uint8_t)(255 * a), (uint8_t)(145 * a), (uint8_t)(145 * a));

    static const int8_t sx[4] = {-1,  1, -1,  1};
    static const int8_t sy[4] = {-1, -1,  1,  1};
    for (int q = 0; q < 4; q++) {
      int dx = sx[q], dy = sy[q];
      canvas.drawLine(cx + dx * 4, cy + dy * 1, cx + dx * 1, cy + dy * 1, cDark);
      canvas.drawLine(cx + dx * 1, cy + dy * 1, cx + dx * 1, cy + dy * 4, cDark);
      cvPixel(cx + dx * 4, cy + dy * 1, cRed);
      cvPixel(cx + dx * 3, cy + dy * 1, cRed);
      cvPixel(cx + dx * 2, cy + dy * 2, cRed);
      cvPixel(cx + dx * 1, cy + dy * 3, cRed);
      cvPixel(cx + dx * 1, cy + dy * 4, cRed);
      cvPixel(cx + dx * 3, cy + dy * 2, cHi);
      cvPixel(cx + dx * 2, cy + dy * 3, cHi);
    }
  }
}
void drawTrimLeaves() {
  for (int i = 0; i < MAX_TRIMLEAF; i++) {
    if (!trimLeaves[i].active) continue;
    canvas.fillEllipse((int)trimLeaves[i].x, (int)trimLeaves[i].y, 3, 2, trimLeaves[i].col);
  }
}
// ---- 雪球：往缸底丟，可能砸中螃蟹 ----
float snowX = 0.0f, crabSnowT = 0.0f;                     // 雪球落在哪裡；螃蟹被雪埋住多久了（0 = 沒有）
bool  snowGold = false;                                   // 雪花魚變金色的時候，雪也是金的
bool  snowAim = false;                                    // 這一球是對著螃蟹丟的
const float SNOW_THROW = 0.56f, SNOW_LAND = 0.78f, SNOW_POP = 3.2f, SNOW_END = 4.8f;
bool snowCrabOK() { return crab.active && !crab.dying && !crab.corpse && crabRide == 0 && crabSnowT <= 0.0f && dgAct != DA_RIDE && (crab.mode == CRAB_WALK || crab.mode == CRAB_WAVE); }
// 雪花魚表演到哪裡了：丟出去的那一刻選好落點，落地時看有沒有砸中
void snowBallStep(const Fish &f, float d, float was, float a) {
  if (was < SNOW_THROW && a >= SNOW_THROW) {
    const float dx = (crab.x - f.x) * d; snowAim = snowCrabOK() && dx > 14.0f && dx < 140.0f && random(0, 4) != 0;
    snowX = snowAim ? crab.x : constrain(f.x + d * (58.0f + random(0, 24)), VIEW_X0 + 30.0f, VIEW_X1 - 30.0f);
  }
  if (a >= SNOW_THROW && a < SNOW_LAND && snowAim && snowCrabOK()) snowX += constrain(crab.x - snowX, -1.2f, 1.2f);
  if (was < SNOW_LAND && a >= SNOW_LAND) {
    const int me = &f - fishes; snowGold = hitT[me] > 1.0f && hitK[me] == 0;
    if (snowCrabOK() && fabsf(crab.x - snowX) < 15.0f) { crabSnowT = 0.001f; crab.vx = 0.0f; }
    for (int k = 0; k < 9; k++) spawnSparkleVel(snowX + (k - 4) * 3, VIEW_Y1 - 8, (k - 4) * 0.28f, -0.5f - (k * 5 % 4) * 0.22f, snowGold ? (k & 1 ? RGB{255, 240, 150} : RGB{240, 170, 50}) : k & 1 ? RGB{236, 248, 255} : RGB{160, 210, 250}, 2, 24.0f, false);
  }
}
// 回傳 true = 螃蟹還在雪裡，不用做別的
bool updateCrabSnow(float dt) {
  if (crabSnowT <= 0.0f) return false;
  const float was = crabSnowT; crabSnowT += dt;
  if (was >= 0.2f && crabSnowT < SNOW_POP && ((crabSnowT > 1.2f && crabSnowT < 1.8f) || crabSnowT > 2.3f) && chance(5)) spawnSparkleVel(crab.x + random(-14, 15), VIEW_Y1 - random(6, 16), random(-5, 6) * 0.08f, -0.2f, snowGold ? RGB{255, 220, 110} : RGB{226, 242, 255}, 2, 18.0f, false);
  if (was < SNOW_POP && crabSnowT >= SNOW_POP) for (int k = 0; k < 14; k++) { const float an = 3.1416f + k * 0.2417f; spawnSparkleVel(crab.x + fastCos(an) * 10, VIEW_Y1 - 8 + fastSin(an) * 8, fastCos(an) * 1.5f, fastSin(an) * (1.0f + (k % 3) * 0.35f), snowGold ? (k & 1 ? RGB{255, 240, 150} : RGB{240, 170, 50}) : k & 1 ? RGB{240, 250, 255} : RGB{168, 214, 250}, 3, 26.0f, false); }
  if (crabSnowT > SNOW_POP) crab.animPhase += 9.0f * dt;
  if (crabSnowT >= SNOW_END) { crabSnowT = 0.0f; if (crab.mode == CRAB_WALK || crab.mode == CRAB_WAVE) { crab.mode = CRAB_WALK; crab.stateTimer = 2.4f; crab.vx = (crab.x < VIEW_X0 + VIEW_W * 0.5f ? 1.0f : -1.0f) * 0.5f; } }
  return true;
}
// 地上的雪堆：半寬 w、高 h，貼著缸底
void drawSnowPile(int cx, int w, int h) {
  if (h < 1 || w < 2) return;
  const uint16_t edge = canvas.color565(120, 166, 214), base = canvas.color565(236, 247, 255), sh = canvas.color565(184, 212, 240), deep = canvas.color565(152, 190, 228);
  for (int r = 0; r < h; r++) {                           // r = 0 是雪堆頂
    const float u = 1.0f - (r + 0.5f) / h; int n = (int)(w * sqrtf(1.0f - u * u) + ((r * 7) % 3 == 0 ? 1 : 0)); const int y = VIEW_Y1 - h + r, x0 = max(VIEW_X0, cx - n), x1 = min(VIEW_X1, cx + n); if (x1 <= x0) continue;
    cvFillRect(x0, y, x1 - x0 + 1, 1, r == 0 ? edge : base); if (r == 0) continue;
    const int s0 = max(x0, cx + n / 3 - r / 4); cvFillRect(s0, y, x1 - s0 + 1, 1, sh); if (r > h * 2 / 3) cvFillRect(max(x0, cx + n / 2), y, x1 - max(x0, cx + n / 2) + 1, 1, deep);
    cvPixel(x0, y, edge); cvPixel(x1, y, edge);
  }
}
void drawCrabSnowIn();
void drawCrabSnow() { gildAmt = snowGold ? 32 : 0; drawCrabSnowIn(); gildAmt = 0; }
void drawCrabSnowIn() {
  const float T = crabSnowT; if (T <= 0.0f || crab.dying) return;
  const float pix = getCrabPixSize(crab); const int W = (int)(CRAB_W * pix * 0.5f) + 5, H = (int)(CRAB_H * pix) + 6;
  if (T < SNOW_POP) {
    const float g = dgEase(T / 0.2f), s1 = T > 1.2f && T < 1.8f ? fastSin((T - 1.2f) * 5.236f) : 0.0f, s2 = T > 2.3f ? min(1.0f, (T - 2.3f) * 2.0f) : 0.0f;      // 先輕輕抖一下，再用力抖
    const int jx = iround(fastSin(T * 44.0f) * (1.2f * s1 + 2.4f * s2)), h = (int)(H * g) - (int)(2.0f * s2 * fabsf(fastSin(T * 22.0f)));
    drawSnowPile((int)crab.x + jx, W, h);
    if (T > 0.8f) {                                       // 兩顆眼睛從雪堆頂冒出來張望
      const int up = (int)(5.0f * dgEase((T - 0.8f) / 0.25f)), look = T > 1.8f && T < 2.3f ? (T < 2.05f ? -1 : 1) : 0; const bool shut = (T > 1.05f && T < 1.15f) || (s2 > 0.0f && fmodf(T, 0.3f) < 0.15f);
      for (int k = -1; k <= 1; k += 2) {
        const int ex = (int)crab.x + jx + k * 4, ey = VIEW_Y1 - h - up; cvFillRect(ex - 1, ey + 2, 2, up, canvas.color565(245, 92, 48));
        if (shut) cvFillRect(ex - 2, ey + 1, 4, 1, canvas.color565(172, 40, 30)); else { cvFillRect(ex - 2, ey - 1, 4, 4, TFT_WHITE); cvFillRect(ex - 1 + look, ey, 2, 2, TFT_BLACK); }
      }
    }
    return;
  }
  const float q = (T - SNOW_POP) / (SNOW_END - SNOW_POP), left = 1.0f - dgEase(q);      // 鑽出來了：腳邊的雪慢慢化掉，頭上那一小坨滑下來
  drawSnowPile((int)crab.x, (int)(W * (0.8f + 0.3f * left)), (int)(5.0f * left + 0.5f));
  if (q < 0.75f) {
    const float hop = T - SNOW_POP < 0.45f ? fastSin((T - SNOW_POP) * 6.981f) * 9.0f : 0.0f, sl = max(0.0f, q - 0.42f) / 0.33f; const int cx = (int)(crab.x + 13.0f * sl), cy = VIEW_Y1 - (int)(CRAB_H * pix - 3.0f * pix + hop) + (int)(CRAB_H * pix * sl * sl);
    cvFillRect(cx - 5, cy - 2, 10, 2, canvas.color565(200, 224, 246)); cvFillRect(cx - 4, cy - 4, 8, 2, canvas.color565(240, 249, 255)); cvFillRect(cx - 2, cy - 5, 4, 1, TFT_WHITE);
  }
}

void drawOnePixelCrab(const Crab &cr) {
  if (!cr.active) return;
  float ageR   = constrain(cr.age / cr.maxAge, 0.0f, 1.0f);
  float bright  = cr.corpse ? 0.62f : (cr.dying ? max(0.62f, 1.0f - cr.dyingProgress * 0.38f) : 1.0f);
  if (bright <= 0.03f) return;

  float pixSize = getCrabPixSize(cr);

  uint16_t colClaw  = cr.corpse ? canvas.color565(116, 122, 132) : toJewelColor({255, 118, 48},  ageR, 0.0f, bright);
  uint16_t colShell = cr.corpse ? canvas.color565(150, 154, 160) : toJewelColor({245, 72,  48},  ageR, 0.0f, bright);
  uint16_t colDark  = cr.corpse ? canvas.color565(78, 82, 92) : toJewelColor({172, 40,  30},  ageR, 0.0f, bright);
  uint16_t colBelly = cr.corpse ? canvas.color565(176, 178, 184) : toJewelColor({255, 188, 132}, ageR, 0.0f, bright);
  uint16_t colEyeW  = canvas.color565((uint8_t)(250 * bright), (uint8_t)(250 * bright), (uint8_t)(250 * bright));

  int  frame = 0;
  bool asleep = !cr.corpse && (cr.mode == CRAB_HOME_SLEEP || (cr.mode == CRAB_HOME_REST && fmodf(cr.animPhase, 7.0f) < 0.45f)); // 睡覺閉眼、休息時偶爾眨眼
  if      (cr.corpse || cr.mode == CRAB_HIDE || cr.mode == CRAB_HOME_REST || cr.mode == CRAB_HOME_SLEEP) frame = 2;
  else if (cr.mode == CRAB_STARTLED) frame = 1;
  else if (cr.mode == CRAB_TRIM) frame = (((int)cr.animPhase) & 1) ? 2 : 1;
  else if (cr.mode == CRAB_WAVE || cr.mode == CRAB_HAUL_FISH || cr.mode == CRAB_HAUL_CRAB) frame = (((int)cr.animPhase) & 1) ? 3 : 0;
  else                             frame = ((int)cr.animPhase) & 1;

  int wTotal = (int)(CRAB_W * pixSize), hTotal = (int)(CRAB_H * pixSize);
  int originX = (int)(cr.x - wTotal * 0.5f), originY = VIEW_Y1 - hTotal;
  bool panic = (!cr.corpse && !cr.dying && cr.mode == CRAB_RIDE && crabRide >= 2);   // 被載起來才開始驚慌
  if (panic) {
    float now = (millis() % 100000UL) * 0.001f;
    int   beat = (int)(now * ((crabRide == 5) ? 5.0f : 9.0f));
    frame = (crabRide == 5) ? 2 : ((beat % 4 == 0) ? 0 : (beat % 4 == 1) ? 3 : (beat % 4 == 2) ? 1 : 3);   // 嚇呆時縮成一團，在背上亂揮鉗子
    originX += (beat & 1) ? 1 : -1;                       // 發抖
    originY -= (int)crabLift;
  }
  if (!cr.corpse && cr.mode == CRAB_HOME_SLEEP && fastSin(cr.animPhase) > 0.0f) originY += 1;      // 睡著時慢慢起伏
  if (!cr.corpse && cr.mode == CRAB_STARTLED) originY -= (int)(fabsf(fastSin(cr.animPhase)) * 5.0f); // 嚇得跳起來

  if (&cr == &crab && crabSnowT >= SNOW_POP) { const float u = crabSnowT - SNOW_POP; if (u < 0.45f) originY -= (int)(fastSin(u * 6.981f) * 9.0f); else if (u < 1.0f) originX += ((int)(u * 26.0f) & 1) ? 1 : -1; }      // 從雪堆裡跳出來，再甩一甩

  int gx[CRAB_W + 1], gy[CRAB_H + 1]; for (int q = 0; q <= CRAB_W; q++) gx[q] = originX + (int)(q * pixSize); for (int q = 0; q <= CRAB_H; q++) gy[q] = originY + (int)(q * pixSize);
  if (panic) {                                                // 整隻以腳底為中心轉（眼睛、嘴巴、冷汗一起轉）
    float now = (millis() % 100000UL) * 0.001f;
    float ca = fastCos(crabTilt), sa = fastSin(crabTilt);
    int   pvX = originX + wTotal / 2, pvY = originY + (int)(11.0f * pixSize);
    auto  toX = [&](float col, float row) { return pvX + iround(((col - 9.0f) * ca - (row - 11.0f) * sa) * pixSize); };
    auto  toY = [&](float col, float row) { return pvY + iround(((col - 9.0f) * sa + (row - 11.0f) * ca) * pixSize); };
    int   ci = (int)(ca * 1024.0f / pixSize), si = (int)(sa * 1024.0f / pixSize);      // 整數運算：每個畫面點反推是哪一格，轉了也不會有破洞
    int   mouthH = (int)((1.8f + 0.7f * fastSin(now * 21.0f)) * 1024.0f), reach = (int)(14.5f * pixSize) + 1;
    uint16_t cMouth = canvas.color565(70, 8, 14);
    for (int dy = -reach; dy <= reach; dy++)
      for (int dx = -reach; dx <= reach; dx++) {
        int u = dx * ci + dy * si + 9 * 1024 + 512 * ci / 1024, v = dy * ci - dx * si + 11 * 1024 + 512 * ci / 1024;
        if (u < 0 || v < 0 || u >= CRAB_W * 1024 || v >= CRAB_H * 1024) continue;
        uint16_t color;
        if (v >= 5 * 1024 && v < 5 * 1024 + mouthH && u >= 7680 && u < 10752) color = cMouth;
        else switch (CRAB_SPRITES[frame][v >> 10][u >> 10]) {
          case 'c': color = colClaw;  break;
          case 'r': color = colShell; break;
          case 'd': color = colDark;  break;
          case 'l': color = colBelly; break;
          case 'w': case 'k': color = colEyeW; break;
          default:  continue;
        }
        cvPixel(pvX + dx, pvY + dy, color);
      }
    bool  big = pixSize > 1.3f;
    float eyeRow = (frame == 2) ? 4.0f : 3.0f;
    for (int side = -1; side <= 1; side += 2) {               // 眼睛只比平常大一點點，眼珠亂轉
      int ex = toX(9.0f + side * 2.0f, eyeRow), ey = toY(9.0f + side * 2.0f, eyeRow);
      canvas.fillCircle(ex, ey, big ? 2 : 1, TFT_WHITE);
      int px = (crabRide == 5) ? iround(fastCos(now * 9.0f + side)) : iround(fastSin(now * 17.0f) * 1.2f);
      int py = (crabRide == 5) ? iround(fastSin(now * 9.0f + side)) : (crabRide >= 2 ? 1 : -1);
      if (big) { px = min(px, 0); py = min(py, 0); }
      cvFillRect(ex + px, ey + py, big ? 2 : 1, big ? 2 : 1, TFT_BLACK);
    }
    for (int k = 0; k < 4; k++) {
      float q = fmodf(now * 1.9f + k * 0.25f, 1.0f), side = (k & 1) ? 1.0f : -1.0f;
      float col = 9.0f + side * (6.0f + q * 6.0f), row = -(2.0f + fastSin(q * 3.1415927f) * 5.0f - q * 4.0f);
      int   dx = toX(col, row), dy = toY(col, row);
      cvFillRect(dx, dy, 2, 2, canvas.color565(120, 205, 255)); cvPixel(dx, dy - 1, TFT_WHITE);
    }
    return;
  }

  // 走路時朝前進的方向微微側身：後面疊幾層深色的殼（sprite stacking），看得到厚度
  static float crabYaw = 0.0f, crabLastX = 0.0f;
  if (!cr.corpse) {
    float moved = cr.x - crabLastX;
    float goal  = (fabsf(moved) > 0.05f && fabsf(moved) < 6.0f) ? ((moved > 0.0f) ? 1.0f : -1.0f) : 0.0f;
    crabYaw  += (goal - crabYaw) * min(1.0f, 0.18f * gFrameScale);
    crabLastX = cr.x;
    if (fabsf(crabYaw) > 0.12f) {
      uint16_t sideShell = toJewelColor({142, 30, 26}, ageR, 0.0f, bright), sideClaw = toJewelColor({186, 74, 28}, ageR, 0.0f, bright);
      for (int k = 4; k >= 1; k--) {                          // 由遠到近
        int shift = iround(-crabYaw * k * 0.55f * pixSize);
        if (shift == 0) continue;
        for (int row = 0; row < 9; row++) {
          int depth = (row < 4) ? 1 : 4;                      // 殼最厚，鉗子薄；腳太細，不疊才不會糊成一團
          if (k > depth) continue;
          int y0 = gy[row], ph = max(1, gy[row + 1] - y0);
          for (int col = 0; col < CRAB_W; col++) {
            char ch = CRAB_SPRITES[frame][row][col];
            if (ch == '.' || (row < 4 && ch != 'c') || (row > 6 && (col < 3 || col > 14))) continue; // 眼睛和腳不疊
            int x0 = gx[col], pw = max(1, gx[col + 1] - x0);
            cvFillRect(x0 + shift, y0, pw, ph, (ch == 'c') ? sideClaw : sideShell);
          }
        }
      }
    }
  }

  for (int row = 0; row < CRAB_H; row++) {
    int y0 = gy[row], ph = max(1, gy[row + 1] - y0);
    for (int col = 0; col < CRAB_W; col++) {
      char ch = CRAB_SPRITES[frame][row][col];
      if (ch == '.') continue;
      uint16_t color;
      if (asleep && (ch == 'w' || ch == 'k')) {            // 閉眼：只留下面一條線
        if (ch == 'w' || CRAB_SPRITES[frame][row + 1][col] == 'k') continue;
        ch = 'd';
      }
      switch (ch) {
        case 'c': color = colClaw;  break;
        case 'r': color = colShell; break;
        case 'd': color = colDark;  break;
        case 'l': color = colBelly; break;
        case 'w': color = colEyeW;  break;
        case 'k': color = (cr.dying || cr.corpse) ? colEyeW : TFT_BLACK; break;
        default:  continue;
      }
      int x0 = gx[col], pw = max(1, gx[col + 1] - x0);
      cvFillRect(x0, y0, pw, ph, color);
    }
  }
  int badgeX = iround(cr.x), badgeY = originY + iround(6.0f * pixSize);
  uint16_t badge = cr.corpse ? canvas.color565(154, 158, 164) : canvas.color565(255, 224, 92);
  cvPixel(badgeX, badgeY - 2, badge);
  cvHLine(badgeX - 2, badgeY, 5, badge);
  cvPixel(badgeX, badgeY + 2, badge);
  cvPixel(badgeX, badgeY, cr.corpse ? colDark : canvas.color565(255, 112, 150));

}

bool isCrabIndoor() {
  return crab.active && !crab.dying && ((crab.mode >= CRAB_GO_HOME && crab.mode <= CRAB_FIND_EGGS) || (crab.mode == CRAB_DELIVER_EGGS && crab.x > CRAB_DOOR_X));
}

// 依高度／位置在控制點之間取直線值
int lerpTable(const int8_t (*p)[2], int n, int v) {
  if (v <= p[0][0]) return p[0][1];
  for (int i = 1; i < n; i++)
    if (v <= p[i][0]) return p[i - 1][1] + (p[i][1] - p[i - 1][1]) * (v - p[i - 1][0]) / (p[i][0] - p[i - 1][0]);
  return p[n - 1][1];
}

// 石洞：一整塊不規則的岩石，洞口斜斜朝左。形狀只算一次，之後直接貼上
const int CAVE_W = 88, CAVE_H = 54, CAVE_X = VIEW_X1 - CAVE_W + 1;
uint8_t caveMap[CAVE_H][CAVE_W];          // 0=空，1..6=岩石暗到亮，7=外框，8..11=洞內深到淺，12=沙，13/14=青苔；+128=畫在螃蟹前面
void buildCaveMap() {
  static const int8_t TOP[18][2]   = {{0,3},{3,12},{6,22},{10,28},{15,31},{19,38},{26,42},{32,40},{37,46},{45,51},{52,48},{58,49},{64,42},{71,40},{76,31},{82,28},{85,22},{87,19}};
  static const int8_t LEFT[7][2]   = {{0,10},{5,8},{11,9},{16,12},{21,15},{25,21},{28,27}};    // 洞口左緣（高度, x）
  static const int8_t RIGHT[7][2]  = {{0,46},{4,48},{10,46},{15,47},{20,42},{25,36},{28,30}};  // 洞口右緣
  static const int8_t FACET[17][3] = {{4,12,4},{10,29,5},{22,37,5},{31,31,3},{42,44,5},{50,33,4},{58,42,3},{54,20,3},{52,6,2},{66,30,4},{64,12,3},{74,34,2},{74,18,2},{80,22,3},{82,6,1},{68,2,1},{40,29,4}};  // 岩面（x, 高度, 亮度）
  for (int r = 0; r < CAVE_H; r++) {
    for (int x = 0; x < CAVE_W; x++) {
      int h = CAVE_H - 1 - r, top = lerpTable(TOP, 18, x), v = 0;
      int xl = lerpTable(LEFT, 7, h), xr = lerpTable(RIGHT, 7, h);
      int n = (((uint32_t)x * 73856093u ^ (uint32_t)r * 19349663u) * 2654435761u) >> 27;          // 石頭表面的小顆粒
      if (h > top) { caveMap[r][x] = 0; continue; }
      if (h < 28 && x >= xl && x <= xr) {                   // 洞裡：左邊的內壁照得到光，越往右越深
        int q = (x - xl) * 5 + h * 2 + (n & 3);
        v = (h < 2) ? 12 : (q < 26) ? 11 : (q < 62) ? 10 : (q < 112) ? 9 : 8;
        if (x == xr || h == 27) v = 7;
        caveMap[r][x] = v; continue;
      }
      int d1 = 30000, d2 = 30000, lv = 3;
      for (int k = 0; k < 17; k++) {
        int dx = x - FACET[k][0], dy = h - FACET[k][1], d = dx * dx + dy * dy * 2 + dx * dy;
        if (d < d1) { d2 = d1; d1 = d; lv = FACET[k][2]; } else if (d < d2) d2 = d;
      }
      v = lv;
      if (d2 - d1 < 14) v = lv - 1;                         // 岩面之間的稜線
      if (n == 5) v--; else if (n == 17) v++;
      if (top - h <= 2) v++;                                // 頂上受光
      if (h < 5) v--;                                       // 底部較暗
      if (h < 26 && x > xr && x <= xr + 2) v = 6;           // 洞口靠近我們的邊緣，厚厚一圈亮邊
      v = constrain(v, 1, 6);
      if (top - h < 1 || h > lerpTable(TOP, 18, max(0, x - 1)) || h > lerpTable(TOP, 18, min(CAVE_W - 1, x + 1))) v = 7;
      bool mossy = (x > 8 && x < 24) || (x > 38 && x < 54) || (x > 66 && x < 75);
      if (mossy && top - h < 2 + ((x * 29 >> 2) & 3)) v = (top - h < 2) ? 14 : 13;
      caveMap[r][x] = v | ((x > 30 || h >= 24) ? 128 : 0);
    }
  }
}
void drawCaveLayer(bool front) {
  static const uint8_t C[15][3] = {{0,0,0},{54,60,88},{72,80,110},{92,101,132},{114,124,154},{140,151,179},{172,182,204},{34,37,58},
                                   {10,11,24},{20,22,42},{34,37,62},{54,58,86},{128,110,88},{56,142,90},{122,208,124}};
  uint16_t pal[15];
  for (int i = 0; i < 15; i++) pal[i] = canvas.color565(C[i][0], C[i][1], C[i][2]);
  for (int r = 0; r < CAVE_H; r++)
    for (int x = 0; x < CAVE_W; x++) {
      uint8_t v = caveMap[r][x];
      if (v && ((v & 128) != 0) == front) cvPixel(CAVE_X + x, VIEW_Y1 - CAVE_H + 1 + r, pal[v & 127]);
    }
}

// 螃蟹在家時夾在洞裡和洞口右側的岩石之間，從左邊走進去
void drawCrabHome(float t) {
  static bool built = false;
  if (!built) { buildCaveMap(); built = true; }
  const int cx = CAVE_X, by = VIEW_Y1;
  drawCaveLayer(false);
  if (isCrabIndoor()) {
    float grabT   = (crab.mode == CRAB_DELIVER_EGGS && crabEggPut < 0.0f) ? crabEggPut + (crabSolo >= 0 ? CRAB_SOLO_SEC : CRAB_GRAB_SEC) : 0.0f;
    bool  passing = grabT > 0.9f && grabT < 1.9f;         // 遞蛋時蛋從胸前經過，畫在螃蟹前面
    for (int i = 0; i < MAX_EGGS; i++) if (isEggHeld(i) && !(passing && i == (crabSolo >= 0 ? crabSolo : 0))) drawEgg(eggs[i], t);      // 抱著的蛋也還在洞裡
    drawOnePixelCrab(crab);
    if (passing) drawEgg(eggs[crabSolo >= 0 ? crabSolo : 0], t);
  }
  drawCaveLayer(true);

  // 珊瑚、小海星
  uint16_t coral = canvas.color565(255, 122, 150), coralHi = canvas.color565(255, 184, 196);
  int sway = iround(fastSin(t * 1.3f) * 1.2f);
  for (int k = -1; k <= 1; k++) {
    int tx = cx + 72 + k * 4 + sway, ty = by - 11 - ((k == 0) ? 4 : 0);
    canvas.drawLine(cx + 72, by, tx, ty, coral); canvas.drawLine(cx + 73, by, tx + 1, ty, coral);
    cvFillRect(tx, ty - 1, 2, 2, coralHi);
  }
  uint16_t star = canvas.color565(255, 190, 84), starD = canvas.color565(236, 132, 56);
  int sx = cx + 58, sy = by - 23;
  cvVLine(sx, sy - 3, 4, star); cvHLine(sx - 3, sy - 1, 7, star); cvFillRect(sx - 1, sy - 1, 3, 3, star);
  cvPixel(sx - 2, sy + 2, star); cvPixel(sx + 2, sy + 2, star); cvPixel(sx, sy, starD);

  if (isCrabIndoor() && crab.mode == CRAB_STARTLED) {                           // 頭上冒出驚嘆號
    int ey = by - 52 - (int)(fabsf(fastSin(crab.animPhase)) * 2.0f), ex = (int)crab.x - 1;
    uint16_t o = canvas.color565(90, 30, 30), y = canvas.color565(255, 226, 84);
    cvFillRect(ex - 1, ey - 1, 5, 8, o); cvFillRect(ex, ey, 3, 6, y);
    cvFillRect(ex - 1, ey + 7, 5, 4, o); cvFillRect(ex, ey + 7, 3, 3, y);
  }
}

void drawPixelCrab() {
  placeRidingCrab();
  drawOnePixelCrab(corpseCrab);
  if (!isCrabIndoor()) { if (crabSnowT < 0.2f || crabSnowT >= SNOW_POP || crab.dying) drawOnePixelCrab(crab); drawCrabSnow(); }
}
// 神龍蛋的環繞特效：兩顆小龍珠拖著光尾繞著蛋轉（轉到後面會被蛋擋住），偶爾劈一道小電弧；顏色跟會孵出的龍一樣
void drawDragonEggAura(const Egg &e, int ex, int ey, float t, bool front) {
  const RGB *P = DRAGON_PAL[dgVar(e.variant)];
  if (dgVar(e.variant) == 4) { if (!front) drawBigGalaxy(ex, ey, 1.0f, t * 0.45f, 0.37f); }      // 星空龍蛋：背後一個銀河慢慢轉，兩顆龍珠照樣繞著蛋
  for (int k = 0; k < 2; k++) {
    const RGB &c = P[k ? 5 : 3];
    float a = t * 3.0f + e.x * 0.1f + k * 3.1415927f, tip = k ? -0.38f : 0.38f;                   // 兩圈往不同邊斜
    for (int j = 7; j >= 0; j--) {                        // 光尾先畫，龍珠最後畫
      float b = a - j * 0.21f, sn = fastSin(b), ox = fastCos(b) * 15.0f;
      if ((sn >= 0.0f) != front) continue;
      int   x = iround(ex + ox), y = iround(ey + sn * 5.0f + ox * tip);
      float m = (1.0f - j * 0.115f) * (front ? 1.0f : 0.65f);
      uint16_t col = canvas.color565((uint8_t)(c.r * m), (uint8_t)(c.g * m), (uint8_t)(c.b * m));
      if (j == 0)      { cvFillCircle(x, y, 2, col); cvPixel(x, y, TFT_WHITE); }
      else if (j <= 3) cvFillRect(x, y, 2, 2, col);
      else             cvPixel(x, y, col);
    }
  }
  if (!front) return;
  int beat = (int)(t * 12.0f);
  if (beat % 9 < 2) {                                     // 小電弧：沿著蛋殼外面跳一下
    float a = (beat / 9) * 2.4f;
    int   px = 0, py = 0;
    for (int j = 0; j <= 4; j++) {
      float b = a + j * 0.34f, r = 10.0f + ((j & 1) ? 3.5f : 0.0f);
      int   x = iround(ex + fastCos(b) * r), y = iround(ey + fastSin(b) * r);
      if (j) cvLine(px, py, x, y, (beat % 9) ? canvas.color565(P[5].r, P[5].g, P[5].b) : (uint16_t)TFT_WHITE);
      px = x; py = y;
    }
  }
  if (chance(16)) spawnSparkleVel(ex + random(-11, 12), ey + random(-6, 7), 0.0f, -0.40f, P[3], 2, 24.0f, false);
}

static float crackX(int k);
// 裂開的蛋殼：左右兩半往旁邊滾開，像兩個碗躺著慢慢淡掉；front = 畫在小魚前面的左半邊
void drawHatchShells(bool front) {
  for (const auto &h : hatchShells) {
    if (!h.active) continue;
    float p = h.t / 1.5f, fade = constrain((1.5f - h.t) / 0.7f, 0.0f, 1.0f), open = min(1.0f, h.t / 0.9f);
    open = 1.0f - (1.0f - open) * (1.0f - open);
    uint16_t shell = canvas.color565((uint8_t)(220 * fade), (uint8_t)(245 * fade), (uint8_t)(255 * fade));
    uint16_t inner = canvas.color565((uint8_t)(55 * fade), (uint8_t)(78 * fade), (uint8_t)(95 * fade));
    if (!front && h.t < 0.7f) {                           // 一圈光往外散
      float g = 1.0f - h.t / 0.7f;
      canvas.drawCircle((int)h.x, (int)h.y, 7 + (int)((1.0f - g) * (h.rare ? 20.0f : 12.0f)), canvas.color565((uint8_t)(h.col.r * g), (uint8_t)(h.col.g * g), (uint8_t)(h.col.b * g)));
    }
    const float sd = front ? -1.0f : 1.0f, ox = sd * 11.0f * open, oy = p * 2.0f;
    float rot = sd * open * 1.45f, ca = fastCos(rot), sa = fastSin(rot);
    int   lx = 0, ly = 0, x0 = 0, y0 = 0;
    for (int k = 0; k <= 16; k++) {                       // 0~8 圓弧（從蛋頂繞到蛋底）、8~16 鋸齒邊
      float ux, uy;
      if (k <= 8) { float a = k * 0.3926991f; ux = sd * fastSin(a) * 7.0f; uy = -fastCos(a) * 7.0f; }
      else        { ux = crackX(16 - k); uy = 7.0f - (k - 8) * 1.75f; }
      int x = iround(h.x + ox + ux * ca - uy * sa), y = iround(h.y + oy + ux * sa + uy * ca);
      if (k == 0) { x0 = x; y0 = y; }
      else        cvLine(lx, ly, x, y, (k <= 8) ? shell : inner);
      lx = x; ly = y;
    }
    cvLine(lx, ly, x0, y0, inner);
  }
}

// ================= 星空龍蛋：先裝成普通的蛋，半小時後一片龍爪劃開裂縫，龍的手伸出來把它換掉 =================
bool eggDisguised(const Egg &e) { return e.species == SP_DRAGON && dgVar(e.variant) == 4 && e.timer < STAR_SWAP_SEC; }
// 裝成哪一種記在孵化時間的小數裡（.00 小丑魚、.25 霓虹燈魚、.50 蝴蝶魚），存檔不用多一格
uint8_t eggDisguise(const Egg &e) { return (uint8_t)(((int)(e.hatchTime * 4.0f + 0.5f) & 3) % 3); }
float eggDisguiseSec() { int k = random(0, 3); for (int n = 0; n < 3 && isSpeciesInTank((uint8_t)k); n++) k = (k + 1) % 3; return k * 0.25f; }
int   swapEgg = -1;                                       // 正在換第幾顆蛋（-1 = 沒有）
float swapT   = 0.0f;
const float SWAP_PUT = 4.9f, SWAP_END = 6.3f;             // 新的蛋放好、整段演完
static float swapSide(const Egg &e) { return e.x < (VIEW_X0 + VIEW_X1) * 0.5f ? 1.0f : -1.0f; }      // 裂縫開在蛋的哪一邊：靠中間、空間大的那邊
static Rift swapRift(const Egg &e) { return {e.x + swapSide(e) * 23.0f, e.y - 8.0f, 25.0f, 7.5f, 0.0f}; }
static float swapCut(float T) { return -0.72f + 1.52f * dgEase((T - 1.10f) / 0.72f); }      // 刀口在裂縫的哪裡：-1 最上面、1 最下面
// 回傳 true = 這顆蛋的時間先停著
bool starEggStep(int i, float dt) {
  Egg &e = eggs[i];
  if (swapEgg >= 0 && !eggs[swapEgg].active) swapEgg = -1;
  if (swapEgg != i) {
    if (!eggDisguised(e) || e.timer + dt < STAR_SWAP_SEC) return false;
    if (swapEgg >= 0 || isEggHeld(i) || e.y < e.targetY - 1.0f) return true;                              // 蛋還沒放好就等一下
    swapEgg = i; swapT = 0.0f; return true;
  }
  const float was = swapT; swapT += dt * 0.88f; const Rift R = swapRift(e); const float T = swapT;
  if (T > 0.95f && T < 1.80f) { const float v = swapCut(T), x = R.x, y = R.y + v * R.h; if (chance(2)) spawnSparkleVel(x, y, random(-10, 11) * 0.09f, random(-6, 7) * 0.08f, random(0, 2) ? RGB{255, 150, 240} : RGB{190, 130, 255}, 2, 11.0f, false); }
  if (was < SWAP_PUT && T >= SWAP_PUT) {                  // 星空龍蛋放好了
    e.timer = STAR_SWAP_SEC; dirtyNeedSave = true;
    for (int k = 0; k < 12; k++) { const float a = k * 0.5236f; spawnSparkleVel(e.x + fastCos(a) * 8, e.y + fastSin(a) * 8, fastCos(a) * 1.0f, fastSin(a) * 0.8f, k & 1 ? RGB{255, 130, 220} : RGB{130, 200, 255}, 3, 26.0f, false); }
  }
  if (T >= SWAP_END) swapEgg = -1;
  return true;
}
// 龍的手（側面）：上面兩根彎彎的指頭、下面拇指；0 = 張開、1 = 半開、2 = 夾緊。k 描邊、d 暗、b 身體、l 亮、h 反光、n w 爪子；大寫 = 後面那根小指頭
static const char *const STAR_HAND[3][40] = {
  {"......................................................",
   "......................................................",
   ".........................kkkkk........................",
   "....................kkkkklhhllkkkk....................",
   "..................kkhhlllbbbbbllhhkkk.................",
   "...............kkkllbbbbdbbbbddbbblllk................",
   "..............khlldbbbbdbbbbbdbbbbbbdlk...............",
   ".............khllbbbbbbdbdddddbbbbbdbbhk..............",
   "............kllbbdbbdddddddkkkddddbdbbbhk.............",
   "...........kllbbbdddddkkkkkKKKkkkkdddbbblk............",
   "..........kllbbbddddkkLLLBHHLLLKK.kkddbbbk............",
   ".........kllbbbbddkkHBBBDBBBBBDLHK..kkdbbbk...........",
   "........khldbbbddkDBBBBDBBBBBDBBBHK...kdddkk..........",
   "......llhlllbbbdkBBBBDDDDDDDDDDBBBLK..kkkkwk..........",
   "llhhlllllbbllbddkDBDDKKKKKKKKKKDDBBBK..kwwwk..........",
   "llllllbbbbbddbdkBDDKK..........KKDDDKK.knwnk..........",
   "bbbbbdbbbbddbdkBDKK..............KKKWK..knwk..........",
   "bbbbbdbbbbdbb.DDK.................KWNK..kwk...........",
   "bbbbdbbbbdbbkKKK..................KNWK..knk...........",
   "bbbbdbbbbdbbKKK...................KWNK...k............",
   "bbbdbbbbbbbb.......................KK.................",
   "bbbdbbbbdbbb..........................................",
   "bbdbbbbbdbbbkkk.......................................",
   "bbdbbbbdbbbbblhk......................................",
   "bdbbbbbdbbbbbllk......................................",
   "dddddddbbbbbbbbhk.....................................",
   "dddddddddbbddbblkk....................................",
   "......ddddddbbbbllk...................................",
   ".........dddbbbbbblkk........k........................",
   "..........kdddbbbddlhkkkk..kkwk.......................",
   "...........kddddbdbbbhllkkkwwnk.......................",
   "............kkddddbbbbbbkwwwnk........................",
   "..............kkdddbbbbdkwwnwk........................",
   "................kkdddddknwnwk.........................",
   "..................kkkkknwnkk..........................",
   ".......................kkk............................",
   "......................................................",
   "......................................................",
   "......................................................",
   "......................................................"},
  {"......................................................",
   "......................................................",
   "......................................................",
   "......................................................",
   "....................kkkkkkkkk.........................",
   ".................kkkhhllllhhlkkkk.....................",
   "...............kklllbbbbdbbbblllhkk...................",
   ".............kkhlldbbbbdbbbbbbdbbhlkk.................",
   "............klhlldbbbbbdbbbbbdbbbbbllk................",
   "..........kklllbbdbbddddddddddbbbbbbdlk...............",
   ".........klllbbbbbdddddkkkkkkkdddbbdbbhk..............",
   "........khllbbbbddddkkkLLBBHLLkkkdddbbbhk.............",
   "........khldbbbbddkkBBBBDBBBBBLLKkkddbbbk.............",
   "......llhlllbbbddkDBBBBDDBBBBDDBHHKkddbblk............",
   "llhhlllllbbllbddkDBDDDDDKDDDDDBBBBLKkddbbk............",
   "llllllbbbbbddbdkBDDKKKKK.KKKKKDDBBBK.kddbkk...........",
   "bbbbbdbbbbddbd.BDKK...........KKDBBBK.kddkk...........",
   "bbbbbdbbbbdbbkKKK...............KDDDKKkkkwk...........",
   "bbbbdbbbbdbbkDKK.................KKKWKknwnk...........",
   "bbbbdbbbbdbbKK...................KNWNK.knwk...........",
   "bbbdbbbbbbbb......................KNWK.kwnk...........",
   "bbbdbbbbdbbbk.....................KWK..knk............",
   "bbdbbbbbdbbblk....................KNK..kwk............",
   "bbdbbbbdbbbbblk....................K....k.............",
   "bdbbbbbdbbbbblhk......................................",
   "dddddddbbbbbbblhk.....................................",
   "dddddddddbbddbbllkk..........k........................",
   "......ddddddbbbbbllkkkk....kkwk.......................",
   ".........ddddbbbbbdlhhlkkkkwwnk.......................",
   "..........kddddbbdbbbbbldkwwnwk.......................",
   "...........kkdddddbbbbbbdkwnwk........................",
   ".............kkddddbbbbdkwnwk.........................",
   "...............kkddddddkwnwk..........................",
   ".................kkkkkkkkkk...........................",
   "......................................................",
   "......................................................",
   "......................................................",
   "......................................................",
   "......................................................",
   "......................................................"},
  {"......................................................",
   "......................................................",
   "......................................................",
   "......................................................",
   "......................................................",
   ".....................kk...............................",
   "................kkkkkhlkkkkkkk........................",
   "..............kkllllhbblllhhllkk......................",
   "............kkhhlbdbbbbbdbbbbbllkk....................",
   "..........kkllllbdbbbbbdbbbbbddbhhkk..................",
   ".........kllllbbbdbbbdddbbbbbdbbbbllk.................",
   "........khllbbbbddddddddddddddbbbbbllk................",
   ".......khhldbbbbdddkkkkkkkkkkdddbbbdllk...............",
   "......llhlllbbdddkkBBBBBDBBBBkkdddbdblhk..............",
   "llhhlllllbbllbddkBBBBBDDDBBBBBDkkddbbblk..............",
   "llllllbbbbbddbkkBDDDDDKKKDDDDDBBBkkdbbbhk.............",
   "bbbbbdbbbbddbkBBDDKKKK...KKKKDDBBBkddbbbk.............",
   "bbbbbdbbbbdbbBDDKK...........KKDBBBkddbbk.............",
   "bbbbdbbbbdbbDDKK...............KDBBBkdbbbk............",
   "bbbbdbbbbdbbKK..................KDDDKkdddk............",
   "bbbdbbbbbbbb.....................KKKKkdkkk............",
   "bbbdbbbbdbbbk....................KWWKkkwnk............",
   "bbdbbbbbdbbblk...................KWNKkwnwk............",
   "bbdbbbbdbbbbblk..................KNWK.kwnk............",
   "bdbbbbbdbbbbblhk............kk...KWK.kwnk.............",
   "dddddddbbbbbbblhkk.........kwwk...K..knk..............",
   "dddddddddbbddbbbllkkkkkkkkkwwnk......kwk..............",
   "......ddddddbbbbbbllhhllkwwwnwk.......k...............",
   "........kddddbbbbddbbbbbdkwnwk........................",
   ".........kkdddddbdbbbbbddknwnk........................",
   "...........kkdddddbbbbddknwnk.........................",
   ".............kkkddddddkknwnk..........................",
   "................kkkkkk.kkkk...........................",
   "......................................................",
   "......................................................",
   "......................................................",
   "......................................................",
   "......................................................",
   "......................................................",
   "......................................................"}};
// (hx,hy) = 夾蛋的位置（蛋的正中央），手腕在 S 那邊，直接接回裂縫裡
static void drawStarHand(float hx, float hy, float S, float bx, float grip, bool back) {      // back = 只畫蛋後面的小指頭
  auto col = [&](char c, float m) { switch (c) { case 'k': return starCol(30, 8, 66, 1); case 'd': return starCol(86, 42, 176, m); case 'b': return starCol(128, 74, 232, m); case 'l': return starCol(176, 130, 255, m); case 'h': return starCol(230, 204, 255, m); case 'n': return starCol(226, 206, 170, m); default: return starCol(255, 250, 232, m); } };
  const char *const *A = STAR_HAND[grip < 0.33f ? 0 : grip < 0.67f ? 1 : 2]; const int D = S > 0 ? -1 : 1, ox = (int)hx, oy = (int)hy - 20;
  static const char KEY[] = "kdblhnw"; uint16_t lut[8][7]; for (int d = 0; d < 8; d++) for (int k = 0; k < 7; k++) lut[d][k] = col(KEY[k], min(1.0f, 0.55f + (d + 0.5f) * 0.07f) * (back ? 0.72f : 1.0f));      // 越靠近裂縫越暗，八種深淺先算好
  const int ibx = (int)bx; for (int x = 0; x < 54; x++) { const int X = ox + D * (x - 26); const uint16_t *L = lut[min(7, abs(X - ibx))]; for (int y = 0; y < 40; y++) { const char c = A[y][x]; if (c == '.' || (c < 'a') != back) continue; int k = 0; while (k < 6 && KEY[k] != (c | 32)) k++; cvPixel(X, oy + y, L[k]); } }
}
// 細長的裂縫：從 y0 到 y1（相對中心），上下兩頭尖尖的，越長越寬，裡面看得到星空；lit = 刀口在哪（比它低的地方剛裂開，最亮）
static void drawSlit(const Rift &r, float y0, float y1, float lit, float t) {
  if (r.open < 0.03f || y1 - y0 < 1.0f) return;
  const float mid = (y0 + y1) * 0.5f, hh = (y1 - y0) * 0.5f, big = hh / r.h;
  if (big > 0.5f) for (int k = 0; k < 10; k++) {          // 旁邊的星塵被吸進去
    const float q = fmodf(t * 0.8f + k * 0.1f, 1.0f), d = 5.0f + 24.0f * (1.0f - q), a = k * 2.4f; const RGB &c = STAR_HUE[k % 3]; backBox((int)(r.x + fastCos(a) * d), (int)(r.y + fastSin(a) * d * 1.1f), k % 3 ? 1 : 2, k % 3 ? 1 : 2, starCol(c.r, c.g, c.b, r.open * min(1.0f, q * 3)));
  }
  for (int i = (int)y0; i <= (int)y1; i++) {
    const float v = (i - mid) / (hh + 0.5f); const int y = (int)r.y + i; if (y < VIEW_Y0 || y > VIEW_Y1) continue;
    const float w = r.w * r.open * big * (1.0f - v * v) * (1.0f + 0.07f * fastSin(i * 0.9f + t * 2.0f)); const int a = (int)(r.x - w), b = max(a, (int)(r.x + w));
    if (b - a < 2) { cvFillRect(a, y, b - a + 1, 1, starCol(246, 214, 255, 1)); continue; }      // 還很細：只有一條亮線
    const int rx8 = (int)(r.x * 256), wi = (int)(65536.0f / (w + 0.01f)), ph = (int)((i * 0.21f - t * 1.6f) * 10430.38f);      // 裡面的雲氣用整數算，一點一點算小數太慢
    for (int x = a + 1; x < b; x++) { const int e = min(256, abs(x * 256 - rx8) * wi >> 16), n = 128 + (int)(sinQ[((ph + x * 5737) >> 8) & 255] >> 9), e2 = e * e >> 8, f = n * (256 - e) >> 8; cvPixel(x, y, (uint16_t)(((16 + ((62 * e2 + 60 * f) >> 8)) >> 3 << 11) | ((8 + ((22 * e2 + 14 * n) >> 8)) >> 2 << 5) | ((44 + ((96 * e2 + 70 * f) >> 8)) >> 3))); }
    const uint32_t z = (uint32_t)(i + 99) * 2654435761u; if (b - a > 4 && z % 5 < 2) { const int x = a + 2 + (int)((z >> 8) % (uint32_t)(b - a - 3)); cvPixel(x, y, starCol(235, 215, 255, 0.45f + 0.55f * fastSin(t * 4.0f + i))); }      // 裡面的星星
    if (i > lit) { cvFillRect(a, y, b - a + 1, 1, TFT_WHITE); continue; }      // 剛切開的地方最亮，跟著刀口走
    cvPixel(a, y, starCol(246, 214, 255, 1)); cvPixel(b, y, starCol(196, 104, 255, 1)); if (w > 2.5f) cvPixel(a + 1, y, starCol(170, 90, 240, 1));
  }
  glowDisc((int)r.x, (int)(r.y + mid), (int)(hh * 0.95f), {130, 60, 230}, 0.36f * r.open);
}
// 一片打橫的小爪子：根部藏在裂縫中線 (x) 裡，尖端往蛋那邊露出來，刀口朝下、正好貼在 y；k = 露出來多少、tilt = 刀尖往下壓多少
static void drawStarBlade(float x, float y, float k, float S, float tilt) {
  const float L = 13.0f; const int n = (int)(L * k); if (n < 2) return;
  for (int pass = 0; pass < 2; pass++) for (int j = 0; j <= n; j++) {      // j = 離尖端多遠
    const float u = j / L, w = 0.4f + 3.6f * sqrtf(u), b0 = y + 1.5f * (1.0f - u) * (1.0f - u) + tilt * 0.45f * (n - j); const int xx = (int)(x - S * (n - j)), b = (int)b0, a = (int)(b0 - w), h = b - a + 1;
    if (!pass) { cvFillRect(xx - 1, a - 1, j == n ? 2 : 3, h + 2, starCol(34, 10, 74, 1)); continue; }
    const float m = 1.0f - 0.55f * u * u; cvFillRect(xx, a, 1, h, starCol(214, 178, 232, m)); if (h > 2) cvPixel(xx, a, starCol(146, 100, 206, m)); cvPixel(xx, b, TFT_WHITE);
  }
}
void drawEggSwap(float t) {
  if (swapEgg >= 0 && !eggs[swapEgg].active) swapEgg = -1;
  if (swapEgg < 0) return;
  const Egg &e = eggs[swapEgg]; const float T = swapT; Rift R = swapRift(e); auto E = [&](float a, float b) { return dgEase((T - a) / (b - a)); };
  const float v = swapCut(T) * R.h, cutY = R.y + v;
  // 先有一條短短的細縫，刀從縫裡長出來時縫跟著變長；往下切的時候縫的下端一直比刀口多一點，最後整條張開
  const float grow = E(0.10f, 0.85f), full = E(1.80f, 2.12f); R.open = (0.62f + 0.38f * full) * (1.0f - E(5.65f, 6.1f));
  const float y0 = dgMix(v - 2.0f - 6.0f * grow, -R.h, E(1.00f, 1.50f)), y1 = dgMix(v + 1.0f + 3.0f * grow, R.h, full);
  if (T < 1.1f) glowDisc((int)R.x, (int)cutY, (int)(8 * grow), {190, 110, 255}, 0.7f * grow * (1.0f - E(0.95f, 1.1f)));
  if (T > 0.10f) drawSlit(R, y0, y1, T < 1.82f ? v : 99.0f, t);
  // 手在哪裡：從裂縫裡橫著伸出來，夾住蛋，再橫著縮回去
  const float S = swapSide(e), IN = R.x + S * 25.0f, DEEP = R.x + S * 44.0f; float hx = IN, hy = e.y; float grip = 0.0f; bool hand = T > 2.05f && T < 5.65f;
  if (T < 2.75f)      hx = dgMix(IN, e.x, E(2.05f, 2.65f));
  else if (T < 3.70f) { grip = E(2.72f, 3.02f); const float q = E(3.05f, 3.70f); hx = dgMix(e.x, DEEP, q); hy -= 4.0f * fastSin(min(1.0f, q * 1.6f) * 3.1415927f); }      // 夾住普通的蛋，拿走
  else if (T < 4.05f) hand = false;
  else if (T < 5.10f) { grip = 1.0f - E(4.86f, 5.08f); const float q = E(4.05f, 4.80f); hx = dgMix(DEEP, e.x, q); hy -= 4.0f * fastSin(max(0.0f, q * 1.6f - 0.6f) * 3.1415927f); }                       // 把星空龍蛋拿出來放下
  else                hx = dgMix(e.x, IN, E(5.10f, 5.60f));
  // 過了裂縫中線的部分不畫：先記下那邊原本的畫面，畫完再蓋回去
  const int bw = 86, bh = 72, bx0 = S > 0 ? (int)R.x - 10 : (int)R.x + 10 - bw + 1, by0 = (int)R.y - 38; uint16_t *keep = hand || T > 3.05f ? (uint16_t *)malloc(bw * bh * 2) : nullptr;
  const int cut = (int)R.x, pa = max(max(bx0, (int)VIEW_X0), S > 0 ? cut + 1 : 0), pb = min(min(bx0 + bw - 1, (int)VIEW_X1), S > 0 ? SCREEN_W : cut - 1);
  auto past = [&](bool save) { if (keep && pb >= pa) for (int r = 0; r < bh; r++) { const int y = by0 + r; if (y < VIEW_Y0 || y > VIEW_Y1) continue; uint16_t *p = canvasBuf + y * SCREEN_W + pa, *q = keep + r * bw + (pa - bx0); if (save) memcpy(q, p, (pb - pa + 1) * 2); else memcpy(p, q, (pb - pa + 1) * 2); } };
  Egg g = e; const bool star = T >= 3.8f, held = T > 3.05f && T < SWAP_PUT; g.timer = star ? max(e.timer, STAR_SWAP_SEC) : min(e.timer, STAR_SWAP_SEC - 1.0f);
  if (held) { g.x = hx; g.y = hy; } else if (T < 2.75f) g.x += 0.8f * fastSin(t * 34.0f) * E(0.2f, 0.8f);                                                      // 被選到的蛋嚇得發抖
  if (hand && keep) { past(true); drawStarHand(hx, hy, S, R.x, grip, true); past(false); }      // 後面的小指頭先畫，蛋會擋住它
  if (held && keep) past(true);
  if (!held || (hand && keep)) drawEgg(g, t);
  if (!held && keep) past(true);
  if (hand && keep) drawStarHand(hx, hy, S, R.x, grip, false);
  past(false); free(keep);
  if (T > 3.7f && T < 4.1f) { const float q = fastSin((T - 3.7f) / 0.4f * 3.1415927f); glowDisc((int)R.x, (int)R.y, (int)(9 * q), {230, 150, 255}, 0.9f * q); cvFillCircle((int)R.x, (int)R.y, (int)(3 * q), TFT_WHITE); }      // 裂縫裡閃一下：換好了
  if (T > 0.18f && T < 2.05f) {                           // 小爪子：從細縫裡慢慢長出來，刀尖往下壓，再往下切；最後縮回裂縫裡
    if (T > 1.10f && T < 1.82f) glowDisc((int)R.x, (int)cutY, 7, {230, 170, 255}, 0.8f);
    drawStarBlade(R.x - S, cutY, E(0.18f, 0.85f) * (1.0f - E(1.82f, 2.05f)), S, E(0.88f, 1.12f) * (1.0f - 0.7f * E(1.12f, 1.45f)));
  }
  if (T > SWAP_PUT) drawShockRing(e.x, e.y, (T - SWAP_PUT) / 0.9f, 34.0f);
  if (T > 6.0f) { const float q = 1.0f - (T - 6.0f) / 0.3f; cvHLine((int)(R.x - 9 * q), (int)R.y, (int)(18 * q) + 1, TFT_WHITE); cvVLine((int)R.x, (int)(R.y - 9 * q), (int)(18 * q) + 1, TFT_WHITE); }
}
// 孵化前的提示（離孵化還有多久）：30 分鐘有眼睛、20 分鐘偶爾抖一陣、10 分鐘抖了停抖了停、5 分鐘裂開一點、1 分鐘裂到一半
// 孵得快的蛋（一開始的兩顆）照比例縮短
static float eggHint(const Egg &e, float sec, float part) { return min(sec, e.hatchTime * part); }
static bool eggHasEyes(const Egg &e, float left) { return left < eggHint(e, 1800.0f, 0.50f); }
static float eggWobble(const Egg &e, float left, float t, float &hop) {
  hop = 0.0f; if (left >= eggHint(e, 1200.0f, 0.45f)) return 0.0f;
  const bool busy = left < eggHint(e, 600.0f, 0.33f), half = left < eggHint(e, 60.0f, 0.18f);
  const float every = busy ? 1.5f : 6.0f, len = busy ? 0.95f : 1.1f, q = fmodf(t + e.targetY * 0.37f + e.x * 0.11f, every); if (q > len) return 0.0f;      // 抖一陣、停一下；快孵化時停得很短
  const float g = min(1.0f, fastSin(q / len * 3.1416f) * 1.5f); hop = fabsf(fastSin(q * 14.0f)) * g * (half ? 1.8f : 1.2f);
  return fastSin(q * 31.0f) * g * (half ? 3.0f : busy ? 2.6f : 2.0f);
}
static float crackX(int k) { static const int8_t X[9] = {0, 1, 2, 0, -2, -1, 1, 2, 0}; return X[k]; }      // 裂痕的鋸齒，破開的兩半蛋殼也用同一條
// 裂痕從蛋頂往下裂，共 8 格：裂開一點 = 2 格，裂到一半 = 4 格，最後 2 秒裂到底。新裂開的那一下掉幾片碎殼
static void drawEggCracks(const Egg &e, int ex, int ey, float left) {
  const float C = eggHint(e, 300.0f, 0.25f), H = eggHint(e, 60.0f, 0.18f); if (left >= C) return;
  const float a = left < H ? H - left : C - left; const int n = left < 2.0f ? min(8, 4 + (int)((2.0f - left) * 2.6f)) : left < H ? 2 + min(2, 1 + (int)(a * 2.0f)) : min(2, 1 + (int)(a * 2.0f));
  int px = ex, py = ey - 7; for (int k = 1; k <= n; k++) { const int x = ex + (int)crackX(k), y = ey - 7 + k * 14 / 8; cvLine(px, py, x, y, TFT_WHITE); px = x; py = y; }
  if (a < 1.1f && left > 2.0f) for (int k = 0; k < 4; k++) cvFillRect((int)(ex + (k - 1.5f) * 6.0f * a), (int)(ey - 7 - 6.0f * a + 15.0f * a * a), k & 1 ? 1 : 2, 1, canvas.color565(220, 245, 255));      // 碎殼
}
void drawEgg(const Egg &e0, float t) {
  if (!e0.active) return;
  Egg e = e0; if (eggDisguised(e0)) { e.species = eggDisguise(e0); e.variant = 0; getSpeciesPalette(e.species, 0, e.body, e.stripe, e.fin); }      // 還在裝普通的蛋
  float p = constrain(e.timer / e.hatchTime, 0.0f, 1.0f);
  float left   = e.hatchTime - e.timer;                   // 還有幾秒孵化
  float hop, wobble = eggWobble(e, left, t, hop);
  if (left < 0.35f) { wobble *= max(0.0f, left / 0.35f); hop *= max(0.0f, left / 0.35f); }    // 裂開前停下來，接得上蛋殼的位置
  int ex = (int)(e.x + wobble), ey = (int)(e.y - hop);

  RGB yolkRgb = getEggRGB(e, t);
  if (isRareSpecies(e.species)) {
    float pulse = 0.5f + 0.5f * fastSin(t * 4.5f);
    uint16_t auraCol = canvas.color565((uint8_t)(yolkRgb.r * pulse), (uint8_t)(yolkRgb.g * pulse), (uint8_t)(yolkRgb.b * pulse));
    canvas.drawCircle(ex, ey, 9 + (int)(pulse * 2), auraCol);
    if (e.species == SP_DRAGON)   drawDragonEggAura(e, ex, ey, t, false);
    else if (isLimitedSpecies(e.species)) drawLimEggFx(e, ex, ey, t, false);
    else                     drawDiamondStar(ex + 9, ey - 8, 2, TFT_WHITE, auraCol);
  }
  canvas.drawCircle(ex, ey, 7, canvas.color565(220, 245, 255));
  canvas.fillEllipse(ex, ey, 5, 6, canvas.color565(55, 78, 95));
  canvas.fillCircle(ex, ey + 1, 3, canvas.color565(yolkRgb.r, yolkRgb.g, yolkRgb.b));
  if (e.species >= SP_DRAGON || e.species == SP_BETTA) {  // 有好幾種顏色的：底下多一道鰭的顏色，更好認
    RGB b, s, f;
    getSpeciesPalette(e.species, e.variant, b, s, f);
    uint16_t cf = canvas.color565(f.r, f.g, f.b);
    cvHLine(ex - 2, ey + 3, 5, cf); cvHLine(ex - 1, ey + 4, 3, cf);
  }
  cvPixel(ex - 2, ey - 3, TFT_WHITE);
  if (eggHasEyes(e, left)) { cvPixel(ex - 1, ey, TFT_BLACK); cvPixel(ex + 1, ey, TFT_BLACK); }
  drawEggCracks(e, ex, ey, left);
  if (e.species == SP_DRAGON) drawDragonEggAura(e, ex, ey, t, true);
  else if (isLimitedSpecies(e.species)) drawLimEggFx(e, ex, ey, t, true);
}
void drawHeart(const Heart &h) {
  if (!h.active) return;

  // 5 層立體光澤像素愛心（深色外框＋漸層粉＋高光＋白色反光點）
  static const char* const HEART_3D[10] = {
    "..OO...OO..",
    ".OHhO.OPpO.",
    "OHWppOPppPO",
    "OHpppPpppPO",
    "OPpppppppPO",
    ".OPpppppPO.",
    "..OPpppPO..",
    "...OPpPO...",
    "....OPO....",
    ".....O....."
  };

  // 飄升時微微左右搖擺＋最後越縮越小直到消失（顏色不變暗）
  int k  = (int)(constrain(h.life / 18.0f, 0.0f, 1.0f) * 256.0f);
  int w  = (11 * k + 128) >> 8, hh = (10 * k + 128) >> 8;
  if (w < 1 || hh < 1) return;
  static const char* const HEART_S5[5] = {".P.P.", "PHpPP", "PpppP", ".PpP.", "..P.."};   // 縮到很小時直接縮放會變形，改用小愛心
  static const char* const HEART_S3[3] = {"P.P", "PPP", ".P."};
  const char* const *small = nullptr;
  if      (w <= 1) { w = hh = 1; }
  else if (w <= 3) { small = HEART_S3; w = hh = 3; }
  else if (w <= 6) { small = HEART_S5; w = hh = 5; }
  int ox = (int)(h.x + fastSin(h.life * 0.25f) * 2.0f) - w / 2;
  int oy = (int)h.y - hh / 2;

  uint16_t cO = canvas.color565(184, 40, 96);
  uint16_t cP = canvas.color565(255, 79, 139);
  uint16_t cp = canvas.color565(255, 115, 166);
  uint16_t cH = canvas.color565(255, 166, 200);
  uint16_t cW = canvas.color565(255, 255, 255);

  for (int r = 0; r < hh; r++) {
    for (int c = 0; c < w; c++) {
      char ch = small ? small[r][c] : HEART_3D[(r * 2 + 1) * 10 / (hh * 2)][(c * 2 + 1) * 11 / (w * 2)];
      if (ch == '.') continue;
      uint16_t col = cP;
      if      (ch == 'O') col = cO;
      else if (ch == 'p') col = cp;
      else if (ch == 'H' || ch == 'h') col = cH;
      else if (ch == 'W') col = cW;
      cvPixel(ox + c, oy + r, col);
    }
  }
}
static const RGB FOOD_COL[3] = {{255, 176, 46}, {238, 92, 52}, {132, 200, 74}};
static inline int foodKind(const Food &p) { return (int)(p.phase * 10.0f + 0.5f) % 3; }
void foodCrumbs(const Food &p) { for (int k = 0; k < 6; k++) { const float a = k * 1.0472f + p.phase; spawnSparkleVel(p.x, p.y, fastCos(a) * 0.55f, fastSin(a) * 0.45f - 0.1f, FOOD_COL[foodKind(p)], 1, 16.0f, false); } }
void drawFood(const Food &p, float t) {
  if (!p.active) return;
  const RGB &c = FOOD_COL[foodKind(p)]; const float sw = p.enteredWater ? fastSin(t * 2.6f + p.phase) : 0.0f;
  const int x = (int)(p.x + sw * 2.5f), y = (int)p.y, lean = sw > 0.45f ? 1 : sw < -0.45f ? -1 : 0;      // 邊晃邊歪向一邊
  const uint16_t mid = canvas.color565(c.r, c.g, c.b), dk = canvas.color565((uint8_t)(c.r * 0.55f), (uint8_t)(c.g * 0.50f), (uint8_t)(c.b * 0.50f)), lt = canvas.color565((uint8_t)(c.r + (255 - c.r) * 0.55f), (uint8_t)(c.g + (255 - c.g) * 0.55f), (uint8_t)(c.b + (255 - c.b) * 0.55f));
  cvFillRect(x - 1 - lean, y - 2, 3, 1, lt); cvFillRect(x - 2, y - 1, 5, 2, mid); cvFillRect(x - 2, y + 1, 5, 1, dk); cvFillRect(x - 1 + lean, y + 2, 3, 1, dk); cvFillRect(x - 1 - lean, y - 1, 2, 1, TFT_WHITE);
}
void drawSparkle(const Sparkle &sp) {
  if (!sp.active) return;
  float a = sp.life / sp.maxLife;
  uint16_t col = canvas.color565((uint8_t)(sp.col.r * a), (uint8_t)(sp.col.g * a), (uint8_t)(sp.col.b * a));
  int r = (a > 0.45f) ? sp.size : 1;
  if (sp.isSnow) drawSnowflake((int)sp.x, (int)sp.y, r, col);
  else           drawDiamondStar((int)sp.x, (int)sp.y, r, TFT_WHITE, col);
}
void drawBubble(const Bubble &b, float t) {
  int bx = (int)(b.x + fastSin(t * 2.5f + b.phase) * 3.0f), by = (int)b.y, r = (int)b.radius;
  if (b.isSpirit) canvas.fillCircle(bx, by, max(1, r - 1), canvas.color565(215, 240, 255));
  else {
    canvas.drawCircle(bx, by, r, canvas.color565(130, 225, 255));
    if (r >= 3) cvPixel(bx - 1, by - 1, TFT_WHITE);
  }
}

// 每秒只換算一次本地時間；未對時回傳 nullptr
const struct tm *wallClock() {
  if (!timeSynced) return nullptr;
  static time_t cachedSec = 0;
  static struct tm cachedTm;
  time_t nowSec = time(nullptr);
  if (nowSec < 1700000000L) return nullptr;
  if (nowSec != cachedSec) { localtime_r(&nowSec, &cachedTm); cachedSec = nowSec; }
  return &cachedTm;
}

// ================= 全畫面跨年 10 秒倒計時＋彩色像素煙花秀 =================
int getNewYearShowState(int &outSecLeft, int &outYear) {
  if (FORCE_NYE_TEST) {
    unsigned long cycleSec = (millis() / 1000UL) % 40UL;
    outYear = 2027;
    if (cycleSec < 10UL) {
      outSecLeft = (int)(10UL - cycleSec);
      return 1;
    }
    outSecLeft = 0;
    return 2;
  }
  const struct tm *now = wallClock();
  if (!now) return 0;
  const struct tm &ti = *now;
  if (ti.tm_mon == 11 && ti.tm_mday == 31 && ti.tm_hour == 23 && ti.tm_min == 59 && ti.tm_sec >= 50) {
    outSecLeft = 60 - ti.tm_sec; // 10..1
    outYear    = ti.tm_year + 1900 + 1;
    return 1;
  }
  if (ti.tm_mon == 0 && ti.tm_mday == 1 && ti.tm_hour == 0 && ti.tm_min <= 2) {
    outSecLeft = 0;
    outYear    = ti.tm_year + 1900;
    return 2;
  }
  return 0;
}

// ================= 跨年倒數專用：圓胖立體像素數字（8x10 自製字形，貼紙白邊＋漸層＋彈跳壓扁） =================
static const uint8_t NYE_DIGITS[10][10] = {
  {0x7E, 0xFF, 0xE7, 0xE7, 0xE7, 0xE7, 0xE7, 0xE7, 0xFF, 0x7E}, // 0
  {0x1C, 0x3C, 0x7C, 0x7C, 0x1C, 0x1C, 0x1C, 0x1C, 0x7F, 0x7F}, // 1
  {0x7E, 0xFF, 0xE7, 0x07, 0x0F, 0x1E, 0x3C, 0x78, 0xFF, 0xFF}, // 2
  {0x7E, 0xFF, 0xE7, 0x07, 0x3E, 0x3E, 0x07, 0xE7, 0xFF, 0x7E}, // 3
  {0x0E, 0x1E, 0x3E, 0x7E, 0xEE, 0xEE, 0xFF, 0xFF, 0x0E, 0x0E}, // 4
  {0xFF, 0xFF, 0xE0, 0xFE, 0xFF, 0x07, 0x07, 0xE7, 0xFF, 0x7E}, // 5
  {0x3E, 0x7E, 0xE0, 0xFE, 0xFF, 0xE7, 0xE7, 0xE7, 0xFF, 0x7E}, // 6
  {0xFF, 0xFF, 0x07, 0x0E, 0x0E, 0x1C, 0x1C, 0x38, 0x38, 0x38}, // 7
  {0x7E, 0xFF, 0xE7, 0xE7, 0x7E, 0xFF, 0xE7, 0xE7, 0xFF, 0x7E}, // 8
  {0x7E, 0xFF, 0xE7, 0xE7, 0xE7, 0xFF, 0x7F, 0x07, 0x7E, 0x7C}  // 9
};
// 每一秒一個顏色（索引 = 剩餘秒數）：上亮下深的漸層
static const RGB NYE_TOP[11] = {
  {255, 255, 255}, {255, 150, 170}, {255, 170, 215}, {255, 214, 120}, {190, 240, 130}, {130, 240, 200},
  {130, 222, 255}, {160, 190, 255}, {212, 170, 255}, {255, 170, 215}, {255, 226, 120}
};
static const RGB NYE_BOT[11] = {
  {200, 200, 200}, {255, 48, 84},   {250, 70, 160},  {255, 120, 30},  {74, 190, 66},   {24, 178, 146},
  {30, 142, 240},  {78, 104, 240},  {150, 84, 240},  {240, 84, 160},  {255, 160, 24}
};

// 以 (cx, cy) 為中心畫倒數數字；sx / sy 為每格寬高（像素），兩者不同時就是壓扁或拉長
void drawNyeCountNumber(int n, int cx, int cy, float sx, float sy, float t) {
  int digits[2], cnt = 0;
  if (n >= 10) digits[cnt++] = (n / 10) % 10;
  digits[cnt++] = n % 10;

  const float gap = 1.0f;                                  // 兩個數字的間距（格）
  float x0f = cx - (cnt * 8 + (cnt - 1) * gap) * sx * 0.5f;
  float y0f = cy - 5.0f * sy;
  int rowY[11];
  for (int r = 0; r <= 10; r++) rowY[r] = iround(y0f + r * sy);

  RGB top = NYE_TOP[constrain(n, 0, 10)], bot = NYE_BOT[constrain(n, 0, 10)];
  uint16_t rowCol[10];
  for (int r = 0; r < 10; r++) {
    float k = r / 9.0f;
    rowCol[r] = canvas.color565((uint8_t)(top.r + (bot.r - top.r) * k), (uint8_t)(top.g + (bot.g - top.g) * k), (uint8_t)(top.b + (bot.b - top.b) * k));
  }
  uint16_t cSide  = canvas.color565(bot.r / 2, bot.g / 2, bot.b / 2);       // 立體側面
  uint16_t cInk   = canvas.color565(46, 22, 58);
  uint16_t cGloss = canvas.color565(255, 250, 240);
  const int depth = 4;
  int shine = (int)(fmodf(t, 1.0f) * 34.0f) - 6;           // 每秒掃過一次的反光（單位：格）

  // 由外到內：白色貼紙邊 → 深色描邊 → 側面 → 正面
  for (int pass = 0; pass < 4; pass++) {
    for (int d = 0; d < cnt; d++) {
      const uint8_t *g = NYE_DIGITS[digits[d]];
      float dx0 = x0f + d * (8 + gap) * sx;
      for (int r = 0; r < 10; r++) {
        int y = rowY[r], h = rowY[r + 1] - y;
        for (int c = 0; c < 8; ) {
          if (!(g[r] & (0x80 >> c))) { c++; continue; }
          int c1 = c;
          while (c1 < 8 && (g[r] & (0x80 >> c1))) c1++;    // 同一列連續的格子合併成一塊畫，比較快
          int x = iround(dx0 + c * sx), w = iround(dx0 + c1 * sx) - x;
          if (pass == 0) {
            cvFillRect(x - 5, y - 3, w + 10, h + 6 + depth, TFT_WHITE);
            cvFillRect(x - 3, y - 5, w + 6, h + 10 + depth, TFT_WHITE);
          } else if (pass == 1) {
            cvFillRect(x - 3, y - 1, w + 6, h + 2 + depth, cInk);
            cvFillRect(x - 1, y - 3, w + 2, h + 6 + depth, cInk);
          } else if (pass == 2) {
            cvFillRect(x, y + depth, w, h, cSide);
          } else {
            cvFillRect(x, y, w, h, rowCol[r]);
            int sc = shine - r / 2 - d * 9;                // 斜向反光
            for (int k = sc; k < sc + 2; k++) {
              if (k < c || k >= c1) continue;
              int gx = iround(dx0 + k * sx);
              cvFillRect(gx, y, iround(dx0 + (k + 1) * sx) - gx, h, cGloss);
            }
          }
          c = c1;
        }
      }
      if (pass == 3) {                                     // 左上角固定高光，像果凍一樣亮
        for (int c = 0; c < 8; c++) {
          if (!(g[1] & (0x80 >> c))) continue;
          int gx = iround(dx0 + (c + 0.4f) * sx);
          cvFillRect(gx, rowY[1], max(2, (int)(sx * 1.5f)), max(2, (int)(sy * 0.45f)), cGloss);
          cvFillRect(gx, rowY[1], max(2, (int)(sx * 0.45f)), max(2, (int)(sy * 1.1f)), cGloss);
          break;
        }
      }
    }
  }
}

// 倒數畫面：age = 這一秒開始後經過的時間（秒）
void drawNyeCountdown(int n, int cx, int cy, float age, float t) {
  bool finalThree = (n <= 3);
  RGB top = NYE_TOP[constrain(n, 0, 10)];

  // 1. 換秒瞬間向外噴開的放射線
  if (age < 0.38f) {
    float p = age / 0.38f, a = 1.0f - p;
    uint16_t rc = canvas.color565((uint8_t)(top.r * a), (uint8_t)(top.g * a), (uint8_t)(top.b * a));
    float r0 = 44.0f + p * 34.0f, r1 = r0 + 12.0f * a + 2.0f;
    for (int i = 0; i < 12; i++) {
      float ang = i * 0.5236f + 0.26f, c = fastCos(ang), s = fastSin(ang);
      canvas.drawLine((int)(cx + c * r0), (int)(cy + s * r0), (int)(cx + c * r1), (int)(cy + s * r1), rc);
      canvas.drawLine((int)(cx + c * r0) + 1, (int)(cy + s * r0), (int)(cx + c * r1) + 1, (int)(cy + s * r1), rc);
    }
  }

  // 2. 畫面頂部一排 10 顆光點（不擋臉）：剩幾秒就亮幾顆，剛熄滅的那顆會縮小消失
  for (int i = 0; i < 10; i++) {
    int px = cx - 63 + i * 14, py = VIEW_Y0 + 26;
    if (i < n) {
      RGB dc = NYE_TOP[i + 1];
      int r = 3 + ((i == n - 1 && ((int)(t * 6.0f) & 1)) ? 1 : 0); // 下一顆要熄滅的會閃動
      canvas.fillCircle(px, py, r + 1, canvas.color565(46, 22, 58));
      canvas.fillCircle(px, py, r, canvas.color565(dc.r, dc.g, dc.b));
      cvFillRect(px - 1, py - 2, 2, 1, TFT_WHITE);
    } else if (i == n && age < 0.3f) {
      canvas.fillCircle(px, py, max(1, (int)(6.0f * (1.0f - age / 0.3f))), TFT_WHITE);
    } else {
      cvFillRect(px - 1, py - 1, 2, 2, canvas.color565(92, 80, 112));
    }
  }

  // 3. 數字：砸下來 → 壓扁 → 回彈，之後輕輕呼吸
  float base = (n >= 10) ? 4.6f : (finalThree ? 7.4f : 6.4f);
  float pop, sq;
  if (age < 0.12f) {
    pop = 1.75f - 0.75f * (age / 0.12f); sq = 0.0f;
  } else {
    float u = age - 0.12f, damp = max(0.0f, 1.0f - u * 2.0f);
    damp *= damp;
    pop = 1.0f + fastSin(t * 6.2832f) * 0.012f;
    sq  = fastCos(u * 22.0f) * 0.24f * damp;               // 正值 = 壓扁
  }
  int shake = (finalThree && age < 0.45f) ? ((((int)(t * 40.0f)) & 1) ? 2 : -2) : 0;
  float sx = base * pop * (1.0f + sq), sy = base * pop * (1.0f - sq);
  drawNyeCountNumber(n, cx + shake, cy + (int)(base * 5.0f * sq), sx, sy, t);
}

// 一次畫完整行：先畫所有字的白邊、再畫描邊，字與字之間才不會互相蓋住
void drawNyeStickerLine(const NyeGlyph *gl, int cnt, int ink, int white, int depth, int shineX) {
  uint16_t cInk = canvas.color565(46, 22, 58), cGloss = canvas.color565(255, 250, 240);
  for (int pass = 0; pass < 4; pass++) {
    for (int i = 0; i < cnt; i++) {
      const NyeGlyph &g = gl[i];
      const q16 gs = g.s, gx = g.x, gy = g.y;
      if (g.s <= 0.0f) continue;                           // 還沒輪到它彈出來
      uint16_t cSide = canvas.color565(g.bot.r / 2, g.bot.g / 2, g.bot.b / 2);
      for (int r = 0; r < g.numRows; r++) {
        const int r0 = r; if (pass <= 2) while (r + 1 < g.numRows && g.rows[r + 1] == g.rows[r]) r++;      // 上下一樣的列合成一塊
        int y = iround(gy + r0 * gs), h = iround(gy + (r + 1) * gs) - y;
        q16 k = 0; uint16_t col = 0; if (pass == 3) { k = q16(r) / (g.numRows - 1); col = canvas.color565((uint8_t)(g.top.r + (g.bot.r - g.top.r) * k), (uint8_t)(g.top.g + (g.bot.g - g.top.g) * k), (uint8_t)(g.top.b + (g.bot.b - g.top.b) * k)); }
        for (int c = 0; c < g.cols; ) {
          if (!((g.rows[r] >> (g.cols - 1 - c)) & 1)) { c++; continue; }
          int c1 = c;
          while (c1 < g.cols && ((g.rows[r] >> (g.cols - 1 - c1)) & 1)) c1++;
          int x = iround(gx + c * gs), w = iround(gx + c1 * gs) - x;
          if (pass <= 1) {
            int o = (pass == 0) ? (ink + white) : ink;     // 十字形外擴，角落自然變圓
            uint16_t oc = (pass == 0) ? TFT_WHITE : cInk;
            cvFillRect(x - o, y - o + 1, w + o * 2, h + o * 2 - 2 + depth, oc);
            cvFillRect(x - o + 1, y - o, w + o * 2 - 2, h + o * 2 + depth, oc);
          } else if (pass == 2) {
            cvFillRect(x, y + depth, w, h, cSide);
          } else {
            cvFillRect(x, y, w, h, col);
            int s0 = max(x, shineX - r * 2), s1 = min(x + w, shineX - r * 2 + 5); // 斜向掃光
            if (s1 > s0) cvFillRect(s0, y, s1 - s0, h, cGloss);
            if (r == 0) cvFillRect(x + 1, y, max(1, w / 3), max(1, h / 2), cGloss); // 頂部高光
          }
          c = c1;
        }
      }
    }
  }
}

// 彈出動畫的縮放：0 → 超過一點 → 回到 1
float nyePopScale(float age) {
  if (age <= 0.0f) return 0.0f;
  if (age < 0.16f) return 0.3f + age * 6.25f;
  float u = min(1.0f, (age - 0.16f) / 0.22f);
  return 1.3f - 0.3f * u * (2.0f - u);
}

// 煙花秀的標題「HAPPY NEW YEAR」與年份；age = 煙花秀開始後經過的時間（秒）
void drawNyeTitle(int yearNum, int cx, float age, float t) {
  static const char    LETTERS[] = "HAPYNEWR";
  static const uint8_t LETTER_W[8] = {6, 6, 6, 6, 6, 6, 8, 6};
  static const uint8_t LETTER_ROWS[8][7] = {
    {0x33, 0x33, 0x33, 0x3F, 0x3F, 0x33, 0x33}, // H
    {0x1E, 0x3F, 0x33, 0x3F, 0x3F, 0x33, 0x33}, // A
    {0x3E, 0x3F, 0x33, 0x3F, 0x3E, 0x30, 0x30}, // P
    {0x33, 0x33, 0x3F, 0x1E, 0x0C, 0x0C, 0x0C}, // Y
    {0x33, 0x3B, 0x3F, 0x3F, 0x37, 0x33, 0x33}, // N
    {0x3F, 0x3F, 0x30, 0x3E, 0x30, 0x3F, 0x3F}, // E
    {0xDB, 0xDB, 0xDB, 0xDB, 0xFF, 0x7E, 0x66}, // W
    {0x3E, 0x3F, 0x33, 0x3E, 0x3E, 0x37, 0x33}  // R
  };
  static const uint8_t HUE_ORDER[7] = {1, 3, 10, 4, 6, 8, 2};  // 紅橙金綠藍紫粉
  int shineX = cx - 130 + (int)(fmodf(t, 3.0f) * 130.0f);

  // 1. 標題：每個字母一個顏色，依序彈出，之後像波浪一樣輪流跳
  const char *str = "HAPPY NEW YEAR";
  NyeGlyph gl[14];
  int cnt = 0;
  float x = cx - 96.0f;                                    // 整行寬 193px（含字距）
  for (int i = 0; str[i]; i++) {
    if (str[i] == ' ') { x += 6.0f; continue; }
    int k = 0;
    while (LETTERS[k] != str[i]) k++;
    float s = 2.0f * nyePopScale(age - cnt * 0.05f);
    float hop = max(0.0f, fastSin(t * 4.2f - cnt * 0.5f)) * 3.0f;
    int hue = HUE_ORDER[cnt % 7];
    gl[cnt++] = {LETTER_ROWS[k], LETTER_W[k], 7, x + LETTER_W[k] * (1.0f - s * 0.5f), VIEW_Y0 + 18.0f - 3.5f * s - hop, s, NYE_TOP[hue], NYE_BOT[hue]};
    x += LETTER_W[k] * 2.0f + 3.0f;
  }
  drawNyeStickerLine(gl, cnt, 1, 1, 1, shineX);

  // 2. 年份：沿用倒數的胖數字，金色漸層，標題出完後再彈出
  char yr[8];
  snprintf(yr, sizeof(yr), "%d", yearNum);
  int n = (int)strlen(yr);
  float s = 2.25f * nyePopScale(age - 0.65f) * (1.0f + fastSin(t * 5.0f) * 0.02f);
  for (int i = 0; i < n; i++) {
    float mid = cx + (i - (n - 1) * 0.5f) * 23.0f;
    gl[i] = {NYE_DIGITS[yr[i] - '0'], 8, 10, mid - 4.0f * s, VIEW_Y0 + 43.0f - 5.0f * s, s, NYE_TOP[10], NYE_BOT[10]};
  }
  drawNyeStickerLine(gl, n, 2, 1, 2, shineX);
}

// ================= 生日驚喜：當天 0 點，畫面中間長出一個大禮物，點一下打開，在魚缸裡慶生 =================
static uint8_t bdSt = 0; static bool bdOpened = false; static float bdT = 0.0f, bdOutT = 0.0f;      // bdSt：1 = 禮物、2 = 正在打開；bdOpened：打開過、正在慶生；bdOutT：收場走了幾秒
bool isBirthday() { const struct tm *n = wallClock(); if (n) for (auto &d : BDAYS) if (n->tm_mon == d[0] - 1 && n->tm_mday == d[1]) return true; return false; }
bool bdayParty() { return bdOpened; }
float bdayOut() { return min(1.0f, bdOutT / 2.2f); }           // 收場：0 = 還在慶生，1 = 都收好了
int bdayFly() { const float u = bdayOut(); return iround(u * u * 250.0f); }      // 氣球、帽子、字一起往上飄走
bool bdayCover() { return (bdSt == 1 && bdT >= 0.85f) || (bdSt == 2 && bdT < 1.0f); }      // 禮物後面已經全黑，魚缸不用畫
void endBdayParty() { bdOpened = false; bdOutT = 0.0f; }
bool bdayTap() {                                          // 回傳 true = 這一下是給禮物的
  if (!bdSt) return false;
  if (bdSt == 1 && bdT > 1.2f) { bdSt = 2; bdT = 0.0f; }
  return true;
}
static uint16_t bdCol(int r, int g, int b) { return canvas.color565(r, g, b); }
static const uint8_t BD_CF[6][3] = {{255, 90, 120}, {255, 214, 70}, {96, 214, 255}, {140, 240, 120}, {206, 140, 255}, {255, 160, 70}};
static const int BD_CX = (VIEW_X0 + VIEW_X1 + 1) / 2, BD_CY = (VIEW_Y0 + VIEW_Y1 + 1) / 2;
// 禮物的座標：原點在底部中間、往上是負的，大小 1 = 剛好放得進看得見的範圍；搖晃時越上面偏越多
struct BdBox {
  float s, lean, bx, by;
  void box(float x, float y, float w, float h, uint16_t c) const {
    const int y0 = (int)floorf(by + y * s), y1 = (int)floorf(by + (y + h) * s), x0 = (int)floorf(x * s), x1 = (int)floorf((x + w) * s);
    for (int r = max(y0, VIEW_Y0); r < y1 && r <= VIEW_Y1; r++) { const int o = (int)(bx + lean * (by - r)), a = max(VIEW_X0, o + x0), b = min(VIEW_X1 + 1, o + x1); if (b > a) cvFillRect(a, r, b - a, 1, c); }
  }
  void oval(float x, float y, float rx, float ry, uint16_t c) const {
    const int R = max(1, (int)(ry * s)), cy = (int)(by + y * s);
    for (int r = -R; r <= R; r++) { const int yy = cy + r, w = (int)(rx * s * sqrtf(max(0.0f, 1.0f - (float)(r * r) / (R * R + R)))); if (yy < VIEW_Y0 || yy > VIEW_Y1) continue; const int o = (int)(bx + lean * (by - yy) + x * s), a = max(VIEW_X0, o - w), b = min(VIEW_X1, o + w); if (b >= a) cvFillRect(a, yy, b - a + 1, 1, c); }
  }
};
static void drawBdayBody(const BdBox &g, float t) {
  const uint16_t ink = bdCol(86, 10, 40), red = bdCol(236, 56, 92), lit = bdCol(255, 104, 132), dark = bdCol(184, 30, 70), dot = bdCol(255, 176, 194), gold = bdCol(255, 214, 72), goldL = bdCol(255, 244, 170), goldD = bdCol(220, 154, 30);
  g.box(-74, -114, 148, 114, ink); g.box(-71, -114, 142, 111, red); g.box(-71, -114, 12, 111, lit); g.box(49, -114, 22, 111, dark);
  for (int r = 0; r < 4; r++) for (int c = 0; c < 5; c++) { const float x = -56 + c * 28 + (r & 1) * 12, y = -96 + r * 25; if (fabsf(x) < 18 || x > 64) continue; g.box(x - 3, y - 1, 7, 3, dot); g.box(x - 1, y - 3, 3, 7, dot); }
  g.box(-15, -114, 30, 111, goldD); g.box(-12, -114, 24, 111, gold); g.box(-8, -114, 5, 111, goldL);
  g.box(-71, -114, 142, 9, dark);                          // 蓋子的影子
}
static void drawBdayLid(const BdBox &g, float t) {
  const uint16_t ink = bdCol(86, 10, 40), red = bdCol(246, 76, 108), lit = bdCol(255, 140, 160), dark = bdCol(196, 36, 78), gold = bdCol(255, 214, 72), goldL = bdCol(255, 244, 170), goldD = bdCol(220, 154, 30);
  g.box(-83, -146, 166, 35, ink); g.box(-80, -143, 160, 29, red); g.box(-80, -143, 160, 6, lit); g.box(-80, -119, 160, 5, dark); g.box(62, -143, 18, 29, dark);
  g.box(-15, -143, 30, 29, goldD); g.box(-12, -143, 24, 29, gold); g.box(-8, -143, 5, 29, goldL);
  const float f = fastSin(t * 5.0f) * 1.5f;                // 蝴蝶結輕輕拍動
  for (int d = -1; d <= 1; d += 2) {
    g.oval(d * 27, -164 - f, 27, 18, ink); g.oval(d * 27, -164 - f, 24, 15, gold); g.oval(d * 25, -168 - f, 17, 6, goldL); g.oval(d * 25, -162 - f, 13, 7, goldD); 
    for (int k = 0; k < 13; k++) { g.box(d * (6 + k * 2.2f) - 5, -152 + k * 1.5f, 10, 3, k > 11 ? ink : goldD); g.box(d * (6 + k * 2.2f) - 3, -152 + k * 1.5f, 6, 2, gold); }      // 垂下來的緞帶
  }
  g.oval(0, -159, 11, 12, ink); g.oval(0, -159, 8, 9, gold); g.oval(-2, -162, 4, 4, goldL);
}
static void bdDisc(int cx, int cy, int R, uint16_t c) { for (int y = max(-R, VIEW_Y0 - cy); y <= min(R, VIEW_Y1 - cy); y++) { const int w = (int)sqrtf((float)(R * R - y * y)), a = max(VIEW_X0, cx - w), b = min(VIEW_X1, cx + w); if (b >= a) cvFillRect(a, cy + y, b - a + 1, 1, c); } }
static void drawBdayGift(float dt, float t) {
  { const bool on = (bdOpened && bdOutT <= 0.0f && isBirthday()) || (bdSt && bdT > 0.7f); bdHatK = constrain(bdHatK + (on ? dt : -dt) * 1.6f, 0.0f, 1.0f); }      // 魚的生日帽慢慢長出來
  const bool leave = bdSt == 1 && !isBirthday();           // 整天都沒打開：過了半夜慢慢縮回去
  if (leave) { bdT = min(bdT, 1.1f) - dt; if (bdT <= 0.0f) { bdSt = 0; return; } }
  if (!bdSt) {
    if (bdOpened) {                                        // 生日過完了：先收場，再用平常的轉場回到平常的樣子
      if (isBirthday() && bdOutT <= 0.0f) return;
      bdOutT += dt; if (bdOutT > 2.3f && !wiping()) { wipeAction = 4; startWipe(); }
      return;
    }
    if (!isBirthday() || wiping()) return;
    bdSt = 1; bdT = 0.0f;
  }
  if (!leave) bdT += dt;
  const uint16_t white = TFT_WHITE;
  if (bdSt == 1 || bdT < 1.0f) {
    float s = 1.0f; if (bdSt == 1 && bdT < 1.1f) { const float q = bdT / 1.1f - 1.0f; s = 1.0f + q * q * (2.4f * q + 1.4f); }      // 從一點點長大，最後微微彈一下
    if (bdSt == 1 && bdT < 0.85f) bdDisc(BD_CX, BD_CY, (int)(bdT * bdT * 240.0f), 0); else cvFillRect(VIEW_X0, VIEW_Y0, VIEW_W, VIEW_H, 0);      // 後面全黑，跟著禮物從中間散開
    const float q = fmodf(bdT, 2.2f), hard = bdSt == 2 ? 1.0f : q > 1.2f ? fastSin((q - 1.2f) * 3.14159f) : 0.0f, lean = s < 0.98f ? 0.0f : 0.022f * fastSin(t * 2.6f) + 0.045f * hard * fastSin(t * 26.0f);
    BdBox g = {s, lean, (float)BD_CX, BD_CY + 90.0f * s - 4.0f * hard * fabsf(fastSin(t * 13.0f))};
    drawBdayBody(g, t);
    if (bdSt == 1 || bdT < 0.35f) drawBdayLid(g, t);
    else {                                                 // 打開：蓋子飛上去，裡面的光越來越亮
      const float u = bdT - 0.35f; const uint16_t glow = bdCol(255, 246, 190);
      for (int k = 0; k < 9; k++) { const float a = (k - 4) * 0.27f, L = min(1.0f, u * 3.0f) * 130.0f; const uint8_t *c = BD_CF[k % 6]; const int x0 = BD_CX + (k - 4) * 14, y0 = (int)(g.by - 112), x1 = x0 + (int)(fastSin(a) * L), y1 = y0 - (int)(fastCos(a) * L); canvas.fillTriangle(x0, y0, x1 - 7, y1, x1 + 7, y1, bdCol(c[0], c[1], c[2])); }
      g.box(-71, -116, 142, 6, glow);
      BdBox l = g; l.by -= u * 520.0f; l.lean += u * 0.5f; drawBdayLid(l, t);
      for (int k = 0; k < 26; k++) { const uint32_t h = (uint32_t)(k + 1) * 2654435761u; const float vx = ((int)(h >> 24) - 128) * 1.1f, vy = -190.0f - (h >> 12 & 127), x = BD_CX + vx * u, y = g.by - 110 + vy * u + 260.0f * u * u; const uint8_t *c = BD_CF[k % 6]; if (tankView((int)x, (int)y) && tankView((int)x + 4, (int)y + 4)) cvFillRect((int)x, (int)y, 4, 3 + (k & 1), bdCol(c[0], c[1], c[2])); }
      if (u > 0.2f) bdDisc(BD_CX, (int)(g.by - 112), (int)((u - 0.2f) * (u - 0.2f) * 1300.0f), white);
    }
    return;
  }
  if (!bdOpened) { bdOpened = true; cvFillRect(VIEW_X0, VIEW_Y0, VIEW_W, VIEW_H, white); bdT = 1.0f; return; }      // 全白的那一瞬間把蛋糕和氣球擺好
  const float u = (bdT - 1.0f) / 0.8f; if (u >= 1.0f) { bdSt = 0; return; }
  const int R = (int)(u * u * 190.0f);                     // 白光從中間散開
  for (int y = VIEW_Y0; y <= VIEW_Y1; y++) { const int d = y - BD_CY, w = R * R > d * d ? (int)sqrtf((float)(R * R - d * d)) : -1; if (w < 0) { cvFillRect(VIEW_X0, y, VIEW_W, 1, white); continue; } if (BD_CX - w > VIEW_X0) cvFillRect(VIEW_X0, y, BD_CX - w - VIEW_X0, 1, white); if (BD_CX + w < VIEW_X1) cvFillRect(BD_CX + w + 1, y, VIEW_X1 - BD_CX - w, 1, white); }
}
// 兩層奶油蛋糕，三根蠟燭；(cx, by) = 盤子底部中間
static void drawBdayCake(int cx, int by, float t) {
  const float out = bdayOut(), k0 = out < 0.45f ? 1.0f : max(0.0f, 1.0f - (out - 0.45f) / 0.5f); if (k0 <= 0.0f) return;      // 收場時先吹熄蠟燭，再慢慢變小
  const int z0 = (int)(k0 * k0 * (3.0f - 2.0f * k0) * 256.0f);
  auto cvFillRect = [&](int x, int y, int w, int h, uint16_t c) { if (z0 >= 256) { ::cvFillRect(x, y, w, h, c); return; } const int a = cx + ((x - cx) * z0 >> 8), b = cx + ((x + w - cx) * z0 >> 8), d = by + ((y - by) * z0 >> 8), e = by + ((y + h - by) * z0 >> 8); ::cvFillRect(a, d, max(1, b - a), max(1, e - d), c); };
  const uint16_t ink = bdCol(96, 44, 40), cream = bdCol(255, 246, 226), creamD = bdCol(236, 208, 186), pink = bdCol(255, 158, 186), pinkD = bdCol(226, 104, 142), berry = bdCol(236, 44, 62), plate = bdCol(206, 224, 244), plateD = bdCol(128, 154, 190);
  cvFillRect(cx - 27, by - 3, 55, 3, plateD); cvFillRect(cx - 25, by - 4, 51, 2, plate);
  auto tier = [&](int hw, int top, int h) {
    cvFillRect(cx - hw - 1, top - 1, hw * 2 + 3, h + 1, ink); cvFillRect(cx - hw, top, hw * 2 + 1, h, cream); cvFillRect(cx + hw - 4, top, 5, h, creamD); cvFillRect(cx - hw, top + h / 2 + 1, hw * 2 + 1, 2, pinkD);
    for (int x = -hw; x <= hw; x++) { const int k = (x + 60) % 8, d = 4 + (k > 1 && k < 6 ? 2 : 0) + (k == 3 || k == 4); cvFillRect(cx + x, top, 1, d, x > hw - 5 ? pinkD : pink); }      // 往下流的草莓醬
    cvFillRect(cx - hw + 1, top, hw * 2 - 6, 1, bdCol(255, 206, 222));
  };
  tier(22, by - 18, 14); tier(14, by - 31, 13);
  for (int k = 0; k < 2; k++) { const int x = cx + (k ? 16 : -20); cvFillRect(x, by - 22, 5, 4, berry); cvFillRect(x + 1, by - 23, 3, 1, bdCol(90, 190, 80)); cvFillRect(x + 1, by - 21, 1, 1, TFT_WHITE); }
  for (int k = -1; k <= 1; k++) {
    const int x = cx + k * 8 - 1, h = k ? 9 : 11, y = by - 32 - h; const uint8_t *c = BD_CF[k + 2]; cvFillRect(x, y, 3, h, TFT_WHITE); for (int r = 0; r < h; r += 3) cvFillRect(x, y + r, 3, 1, bdCol(c[0], c[1], c[2]));
    if (out > 0.06f + (k + 1) * 0.06f) { if (out < 0.4f) { const float q = out - 0.06f - (k + 1) * 0.06f; for (int r = 0; r < 4; r++) cvFillRect(x + 1 + iround(fastSin(q * 22.0f + r) * 2.0f), y - 3 - r * 3 - (int)(q * 30.0f), 2, 2, bdCol(130 - r * 22, 130 - r * 22, 140 - r * 22)); } continue; }      // 熄了，冒一縷煙
    const int f = (int)(fastSin(t * 11.0f + k * 2.0f) * 1.3f), z = ((int)(t * 9.0f) + k) & 1;      // 火苗閃動
    cvFillRect(x, y - 5, 3, 4, bdCol(255, 150, 40)); cvFillRect(x + 1 + (f > 0), y - 7 - z, 1, 3 + z, bdCol(255, 190, 60)); cvFillRect(x + 1, y - 4, 1, 3, bdCol(255, 250, 200)); 
  }
}
static void bdBalloon(int x, int y, int kx, int ky, int k) {
  const int up = bdayFly() * (4 + k % 3) / 4; y -= up; ky -= up; if (y - 12 < VIEW_Y0) return;
  const uint8_t *c = BD_CF[k % 6]; const uint16_t m = bdCol(c[0], c[1], c[2]), d = bdCol(c[0] * 5 / 8, c[1] * 5 / 8, c[2] * 5 / 8);
  cvLine(x, y + 12, kx, ky, bdCol(150, 150, 172)); canvas.fillEllipse(x, y, 9, 11, d); canvas.fillEllipse(x - 1, y - 1, 8, 10, m); cvFillRect(x - 1, y + 11, 3, 2, d); cvFillRect(x - 5, y - 6, 2, 4, TFT_WHITE); cvFillRect(x - 4, y - 8, 2, 2, TFT_WHITE);
}
static void drawBdayTitle(int cx, int y, float t) {        // HAPPY BIRTHDAY，每個字輪流跳一下
  const float out = bdayOut();
  static const uint8_t G[9][7] = {{17, 17, 17, 31, 17, 17, 17}, {14, 17, 17, 31, 17, 17, 17}, {30, 17, 17, 30, 16, 16, 16}, {17, 17, 10, 4, 4, 4, 4}, {30, 17, 17, 30, 17, 17, 30}, {14, 4, 4, 4, 4, 4, 14}, {30, 17, 17, 30, 20, 18, 17}, {31, 4, 4, 4, 4, 4, 4}, {30, 17, 17, 17, 17, 17, 30}};
  static const int8_t W[14] = {0, 1, 2, 2, 3, -1, 4, 5, 6, 7, 0, 8, 1, 3}; const int ADV = 13, x0 = cx - (14 * ADV - 3) / 2 + 3;
  for (int pass = 0; pass < 2; pass++) for (int i = 0; i < 14; i++) if (W[i] >= 0) {
    const float q = fmodf(t * 1.1f - i * 0.09f + 10.0f, 2.4f); const int hop = q < 0.45f ? (int)(fastSin(q / 0.45f * 3.14159f) * 5.0f) : 0, x = x0 + i * ADV - (i > 5 ? 4 : 0); const uint8_t *c = BD_CF[i % 6]; if (out * 20.0f > i + 1) continue; const uint16_t col = pass ? bdCol(c[0], c[1], c[2]) : bdCol(60, 20, 60);
    for (int r = 0; r < 7; r++) for (int b = 0; b < 5; b++) if (G[W[i]][r] >> (4 - b) & 1) { if (pass) cvFillRect(x + b * 2, y - hop + r * 2, 2, 2, r < 2 ? bdCol(min(255, c[0] + 60), min(255, c[1] + 60), min(255, c[2] + 60)) : col); else cvFillRect(x + b * 2 - 1, y - hop + r * 2 - 1, 4, 5, col); }
  }
}
static void drawBdayConfetti(int n, float t) {
  n = (int)(n * (1.0f - bdayOut()));
  for (int k = 0; k < n; k++) { const uint32_t h = (uint32_t)(k + 5) * 2654435761u; const float q = fmodf(t * (15.0f + (h >> 27)) + (h >> 8 & 511), (float)VIEW_H - 6); const int x = VIEW_X0 + 6 + (int)((h >> 17 & 1023) * (VIEW_W - 14) / 1024) + (int)(fastSin(t * 1.8f + k) * 4.0f), y = VIEW_Y0 + (int)q; const uint8_t *c = BD_CF[k % 6]; if (!tankView(x, y) || !tankView(x + 3, y + 3)) continue; const bool f = ((int)(t * 5.0f) + k) & 1; cvFillRect(x, y, f ? 3 : 2, f ? 2 : 3, bdCol(c[0], c[1], c[2])); }
}

// 慶生的佈置：桌子、蛋糕和氣球在魚後面，字和彩紙在最前面
static void drawBdayTable(float t) {
  for (int i = 0; i < 4; i++) bdBalloon((i < 2 ? VIEW_X0 + 14 : VIEW_X1 - 32) + (i & 1) * 18 + iround(fastSin(t * 1.2f + i) * 2.0f), VIEW_Y0 + 62 + (i & 1) * 16 + iround(fastSin(t * 1.5f + i * 2) * 2.0f), i < 2 ? VIEW_X0 + 20 : VIEW_X1 - 20, VIEW_Y0 + 118, i + 1);
  cvFillRect(BD_CX - 31, VIEW_Y1 - 17, 63, 4, TFT_WHITE);
  for (int x = -31; x <= 31; x++) cvFillRect(BD_CX + x, VIEW_Y1 - 13, 1, 5 + (((x + 40) / 5) & 1) * 2, ((x + 40) / 5) & 1 ? bdCol(255, 158, 186) : bdCol(255, 246, 226));
  cvFillRect(BD_CX - 27, VIEW_Y1 - 7, 4, 7, bdCol(150, 96, 60)); cvFillRect(BD_CX + 24, VIEW_Y1 - 7, 4, 7, bdCol(150, 96, 60));
  drawBdayCake(BD_CX, VIEW_Y1 - 16, t);
}
void updateAndDrawNewYearShow(float dt, float t) {
  int secLeft = 0, yearNum = 2027;
  int st = getNewYearShowState(secLeft, yearNum);
  if (st == 0) {
    nyeLastSec = -1;
    return;
  }

  float step = dt * 50.0f;
  int cx = VIEW_X0 + VIEW_W / 2;
  int cy = VIEW_Y0 + VIEW_H / 2;

  if (st == 1) {
    if (secLeft != nyeLastSec) {
      nyeLastSec = secLeft;
      nyePulse = 1.0f;
    }
    nyePulse -= dt * 1.35f; // 可小於 0，換秒時歸 1

    float age = (1.0f - nyePulse) / 1.35f; // 這一秒開始後經過的時間
    drawNyeCountdown(secLeft, cx, cy + 8, age, t);
    return;
  }

  // 狀態 2：彩色像素煙花秀＋頂部彩虹 HAPPY NEW YEAR 與金色年份
  fwSpawnTimer -= dt;
  if (fwSpawnTimer <= 0.0f) {
    for (int i = 0; i < MAX_FW_ROCKETS; i++) {
      if (!fwRockets[i].active) {
        fwRockets[i] = {
          true,
          (float)random(VIEW_X0 + 34, VIEW_X1 - 34),
          (float)(VIEW_Y1 - 6),
          random(-10, 11) * 0.03f,
          -(3.3f + random(0, 12) * 0.1f),
          (float)random(VIEW_Y0 + 52, VIEW_Y0 + 128),
          hsvToRgb((float)random(0, 360), 0.90f, 1.0f)
        };
        break;
      }
    }
    fwSpawnTimer = 0.45f + random(0, 6) * 0.10f;
  }

  for (int i = 0; i < MAX_FW_ROCKETS; i++) {
    FwRocket &rk = fwRockets[i];
    if (!rk.active) continue;
    float prevX = rk.x, prevY = rk.y;
    rk.x += rk.vx * step;
    rk.y += rk.vy * step;
    uint16_t rc = canvas.color565(rk.col.r, rk.col.g, rk.col.b);
    uint16_t rt = canvas.color565(rk.col.r / 2, rk.col.g / 2, rk.col.b / 2);
    canvas.drawLine((int)prevX, (int)prevY + 5, (int)rk.x, (int)rk.y, rt);
    cvFillRect((int)rk.x - 1, (int)rk.y - 1, 3, 3, rc);
    cvPixel((int)rk.x, (int)rk.y, TFT_WHITE);

    if (rk.y <= rk.targetY) {
      rk.active = false;
      int spawned = 0;
      for (int k = 0; k < 20; k++) {
        for (int sIdx = 0; sIdx < MAX_FW_SPARKS; sIdx++) {
          if (!fwSparks[sIdx].active) {
            float ang = k * (6.283185f / 20.0f) + random(-10, 11) * 0.015f;
            float spd = 1.05f + (k % 3) * 0.48f + random(0, 5) * 0.08f;
            RGB sc = (k % 4 == 0) ? RGB{255, 255, 220} : ((k % 2 == 0) ? rk.col : hsvToRgb(fmodf(t * 90.0f + k * 18.0f, 360.0f), 0.85f, 1.0f));
            float ml = 34.0f + (float)random(0, 18);
            fwSparks[sIdx] = {true, rk.x, rk.y, fastCos(ang) * spd, fastSin(ang) * spd - 0.25f, ml, ml, sc};
            spawned++;
            break;
          }
        }
        if (spawned >= 20) break;
      }
    }
  }

  for (int i = 0; i < MAX_FW_SPARKS; i++) {
    FwSpark &sp = fwSparks[i];
    if (!sp.active) continue;
    sp.x += sp.vx * step;
    sp.y += sp.vy * step;
    sp.vx *= 0.97f;
    sp.vy = sp.vy * 0.97f + 0.042f * step;
    sp.life -= step;
    if (sp.life <= 0.0f || sp.y > VIEW_Y1) { sp.active = false; continue; }

    float frac = sp.life / sp.maxLife;
    // 尾聲閃爍星雨
    if (frac < 0.35f && ((((int)(t * 28.0f) + i) & 1) == 0)) continue;
    float a = min(1.0f, frac * 1.4f);
    int a8 = (int)(a * 256.0f);
    uint16_t sc = canvas.color565((sp.col.r * a8) >> 8, (sp.col.g * a8) >> 8, (sp.col.b * a8) >> 8);
    int px = (int)sp.x, py = (int)sp.y;
    if (frac > 0.55f) {
      cvFillRect(px - 1, py - 1, 2, 2, sc);
      cvPixel(px, py, TFT_WHITE);
    } else {
      cvPixel(px, py, sc);
    }
  }

  if (nyeLastSec != 0) { nyeLastSec = 0; nyePulse = 1.0f; } // 煙花秀剛開始：標題重新彈出
  nyePulse = max(-3.0f, nyePulse - dt);
  drawNyeTitle(yearNum, cx, 1.0f - nyePulse, t);

  // 兩側閃爍金星點綴
  uint16_t sGlow = canvas.color565(255, 206, 68);
  int sr1 = 2 + (((int)(t * 5.0f)) & 1) * 2;
  int sr2 = 2 + (((int)(t * 5.0f + 1.0f)) & 1) * 2;
  drawDiamondStar(cx - 72, VIEW_Y0 + 44, sr1, TFT_WHITE, sGlow);
  drawDiamondStar(cx + 72, VIEW_Y0 + 44, sr2, TFT_WHITE, sGlow);
}

// ================= 夜間錯開作息判斷 =================
bool isFishNightSleepTime(int idx, const Fish &f) {
  int dummySec = 0, dummyYr = 0;
  if (getNewYearShowState(dummySec, dummyYr) != 0) return false; // 跨年秀全員醒來一起看煙花
  const struct tm *now = wallClock();
  if (!now) return false;
  const struct tm &ti = *now;

  // 用不會變的 maxAge 當亂數種子；原本用每張都在變的 f.phase，入睡／起床時段會一直睡睡醒醒
  uint32_t h = (uint32_t)((int)f.maxAge * 31 + idx * 97 + f.generation * 53);
  h ^= (h >> 13);
  const int curSec = (ti.tm_hour * 60 + ti.tm_min) * 60 + ti.tm_sec, sleepSec = 22 * 3600 + idx * 5 % 7 * 10, wakeSec = 6 * 3600 + (idx * 3 + 2) % 7 * 18 + (int)(h % 9);      // 10 點和 6 點，幾分鐘內一條接一條
  return curSec >= sleepSec || curSec < wakeSec;
}

// ================= 開機連 WiFi 的畫面：在魚缸裡，小魚沿著泡泡慢慢游，連上了就加速衝到終點 =================
enum WifiScene : uint8_t { WS_CONNECTING, WS_DONE, WS_SETUP, WS_BOOT, WS_UPDATE, WS_FLASHING, WS_NONE = 255 };   // WS_BOOT：剛開機、WS_UPDATE：等手機或電腦上傳新韌體、WS_FLASHING：正在寫入

void drawWifiText(const char *s, int x, int baseY, const lgfx::GFXfont *font, uint16_t col, bool center) {
  canvas.setFont(font);
  canvas.setTextSize(1);
  canvas.setTextDatum(center ? textdatum_t::baseline_center : textdatum_t::baseline_left);
  canvas.setTextColor(canvas.color565(4, 18, 34));        // 深色影子，疊在水草上也看得清楚
  canvas.drawString(s, x + 1, baseY + 1);
  canvas.setTextColor(col);
  canvas.drawString(s, x, baseY);
}

// 訊號圖示：下面是一顆有表情的泡泡，上面三道弧線。lit = 亮幾道
void drawWifiIcon(int cx, int cy, int lit, uint16_t on, bool happy, float t, bool small) {
  const int r0 = small ? 11 : 16, gap = small ? 6 : 10, thick = small ? 3 : 5;
  uint16_t off = canvas.color565(26, 52, 74);
  for (int y = -42; y <= 0; y++) {
    for (int x = -30; x <= 30; x++) {
      if (abs(x) * 10 > -y * 9) continue;                 // 只畫朝上的扇形
      int d2 = x * x + y * y;
      for (int k = 0; k < 3; k++) {
        int r = r0 + k * gap;
        if (d2 >= r * r && d2 < (r + thick) * (r + thick)) cvPixel(cx + x, cy + y, (k < lit) ? on : off);
      }
    }
  }
  uint16_t ink = canvas.color565(18, 44, 72);
  canvas.fillCircle(cx, cy, small ? 7 : 9, on);
  cvFillRect(cx - (small ? 4 : 5), cy - (small ? 5 : 6), small ? 2 : 3, small ? 1 : 2, TFT_WHITE);            // 反光
  bool blink = fmodf(t, 2.6f) < 0.14f;
  for (int side = -1; side <= 1; side += 2) {
    int ex = cx + side * 4;
    if (happy)      { cvPixel(ex - 1, cy, ink); cvPixel(ex, cy - 1, ink); cvPixel(ex + 1, cy, ink); }
    else if (blink) cvHLine(ex - 1, cy, 2, ink);
    else            cvFillRect(ex - (side > 0 ? 1 : 0), cy - 1, 2, 3, ink);
  }
  cvPixel(cx - 2, cy + 3, ink); cvHLine(cx - 1, cy + 4, 3, ink); cvPixel(cx + 2, cy + 3, ink);
}

// 只有一條魚：位置和速度都是連續的，換畫面也不會跳
const float WIFI_FISH_START = VIEW_X0 + 31.0f, WIFI_FISH_END = VIEW_X1 - 31.0f;
float wifiFishX = WIFI_FISH_START, wifiFishV = 0.0f;
float flashFrac = 0.0f;                                   // 韌體寫到哪裡（0~1）

void updateWifiFish(uint8_t scene, float dt) {
  if (scene == WS_BOOT || scene == WS_SETUP || scene == WS_UPDATE) { wifiFishX = WIFI_FISH_START; wifiFishV = 0.0f; return; }
  float left = WIFI_FISH_END - wifiFishX, want;
  if      (scene == WS_DONE)     want = min(230.0f, left * 4.5f + 8.0f);                      // 連上了：加速衝到終點，快到時減速
  else if (scene == WS_FLASHING) want = max(0.0f, (WIFI_FISH_START + (WIFI_FISH_END - WIFI_FISH_START) * flashFrac - wifiFishX) * 2.0f);
  else                           want = max(0.0f, min(19.0f, (left - 34.0f) * 0.8f));         // 連線中：慢慢游，不會先到終點
  wifiFishV += (want - wifiFishV) * min(1.0f, dt * 5.0f);
  wifiFishX = min(WIFI_FISH_END, wifiFishX + wifiFishV * dt);
  if (wifiFishX >= WIFI_FISH_END - 0.5f) wifiFishV = 0.0f;
}

void drawWifiFish(float y, float dt, float t) {
  static Fish f;
  static float tail = 0.0f;
  tail = fmodf(tail + (6.0f + wifiFishV * 0.085f) * dt, 628.31853f);
  f.active = true; f.species = SP_CLOWN; f.variant = 0;
  f.maxAge = 1000.0f; f.age = 520.0f; f.fullness = 95.0f;
  getSpeciesPalette(f.species, f.variant, f.body, f.stripe, f.fin);
  f.x = wifiFishX; f.y = f.baseY = y; f.turnScale = 1.0f; f.vx = f.targetVx = 0.8f;
  for (int k = 0; k < 8; k++) f.spine[k] = 1.0f;
  f.effort = min(1.0f, 0.45f + wifiFishV * 0.004f); f.phase = 0.0f; f.tailPhase = tail;
  drawUnifiedPixelFish(f, t);
}

// 開機畫面點一下 = 進入韌體更新（要先放開過，免得開機時就按著）
bool bootTapped = false, bootTapArmed = false;
void pollBootTap() {
  static bool was = false;
  static unsigned long downAt = 0;
  bool down = isInputDown();
  if (!bootTapArmed) { bootTapArmed = !down; was = false; return; }
  if (down && !was) downAt = millis();
  else if (!down && was && millis() - downAt >= 40UL) bootTapped = true;
  was = down;
}

void drawWifiPill(const char *text, int cx, int y, float t) {
  float glow = 0.62f + 0.38f * fastSin(t * 3.2f);
  canvas.setFont(&fonts::DejaVu9);
  int w = canvas.textWidth(text) + 18;
  canvas.fillRoundRect(cx - w / 2, y, w, 17, 8, canvas.color565(8, 30, 50));
  canvas.drawRoundRect(cx - w / 2, y, w, 17, 8, canvas.color565((int)(70 * glow) + 20, (int)(130 * glow) + 30, (int)(160 * glow) + 40));
  drawWifiText(text, cx, y + 12, &fonts::DejaVu9, canvas.color565(176, 212, 232), true);
}

void drawWifiCard(int y, const char *num, const char *small, const char *big, uint16_t col) {
  const int w = 158, h = 32, x = VIEW_X0 + (VIEW_W - w) / 2;   // 24.5mm 透鏡：只用中間一塊，邊緣才不會被吃掉
  canvas.fillRoundRect(x, y, w, h, 7, canvas.color565(8, 30, 50));
  canvas.drawRoundRect(x, y, w, h, 7, canvas.color565(34, 84, 116));
  canvas.fillCircle(x + 14, y + 16, 7, col);
  canvas.setFont(&fonts::DejaVu12);
  canvas.setTextDatum(textdatum_t::baseline_center);
  canvas.setTextColor(canvas.color565(10, 34, 56));
  canvas.drawString(num, x + 14, y + 20);
  drawWifiText(small, x + 27, y + 12, &fonts::DejaVu9, canvas.color565(150, 196, 220), false);
  drawWifiText(big,   x + 27, y + 26, &fonts::DejaVu12, TFT_WHITE, false);
}

// 熱點名稱：太長就截短；字型裡沒有中文字，有中文的名稱改顯示 your hotspot
void makeWifiLabel(const char *ssid, char *out) {
  int n = 0;
  for (const uint8_t *p = (const uint8_t *)ssid; *p && n < 32; p++) {
    if (p[0] == 0xE2 && p[1] == 0x80 && p[2] == 0x99) { out[n++] = '\''; p += 2; }      // iPhone 名稱裡的彎撇號
    else if (*p >= 0x80) { strcpy(out, "your hotspot"); return; }
    else out[n++] = (char)*p;
  }
  out[n] = '\0';
  canvas.setFont(&fonts::FreeSansBold9pt7b);
  while (n > 4 && canvas.textWidth(out) > 150) { n--; out[n - 2] = '.'; out[n - 1] = '.'; out[n] = '\0'; }
}

// 圖示、標題和熱點名稱
void drawWifiStatus(uint8_t scene, const char *label, int cx, int dy, float t) {
  uint16_t cCyan = canvas.color565(110, 220, 255), cGreen = canvas.color565(140, 240, 160);
  bool done = (scene == WS_DONE), flashing = (scene == WS_FLASHING);
  const char *full = done ? "Connected!" : flashing ? "Updating..." : "Connecting...";
  int  hop = done ? -(int)(fabsf(fastSin(t * 7.0f)) * 5.0f) : 0;
  drawWifiIcon(cx, 74 + dy + hop, done ? 3 : (int)(t * 2.8f) % 4, done ? cGreen : cCyan, done, t, false);
  char title[20];
  strcpy(title, full);
  if (!done) title[strlen(full) - 3 + (int)(t * 2.8f) % 4] = '\0';
  canvas.setFont(&fonts::FreeSansBold12pt7b);
  int left = cx - canvas.textWidth(full) / 2;         // 點點增減時字不會左右跳
  drawWifiText(title, left, 110 + dy, &fonts::FreeSansBold12pt7b, done ? cGreen : cCyan, false);

  canvas.setFont(&fonts::FreeSansBold9pt7b);            // 熱點名稱的小牌子
  int w = canvas.textWidth(label) + 26;
  canvas.fillRoundRect(cx - w / 2, 119 + dy, w, 25, 12, canvas.color565(8, 30, 50));
  canvas.drawRoundRect(cx - w / 2, 119 + dy, w, 25, 12, canvas.color565(34, 84, 116));
  drawWifiText(label, cx, 137 + dy, &fonts::FreeSansBold9pt7b, TFT_WHITE, true);
}

// 測試更新功能用的版本：畫面上一直有一塊 TEST 牌子（平常是 0）
#ifndef FISH_TEST_BUILD
#define FISH_TEST_BUILD 0
#endif
void drawTestBadge() {
#if FISH_TEST_BUILD
  const int cx = VIEW_X0 + VIEW_W / 2;
  canvas.fillRoundRect(cx - 34, 14, 68, 22, 8, canvas.color565(230, 60, 50));
  canvas.drawRoundRect(cx - 34, 14, 68, 22, 8, TFT_WHITE);
  drawWifiText("TEST", cx, 31, &fonts::FreeSansBold9pt7b, TFT_WHITE, true);
#endif
}

// 這三個畫面共用同一片水草和同一條魚，換的時候只有上面的字淡出淡入；其他的用海水過場
static inline bool sameWifiPlace(uint8_t a, uint8_t b) {
  auto in = [](uint8_t s) { return s == WS_BOOT || s == WS_CONNECTING || s == WS_DONE; };
  return in(a) && in(b);
}
uint8_t wifiShown = WS_NONE;                              // 現在真的畫在螢幕上的畫面（過場前半段還是舊的）

// guest：手機或電腦已經連進來；looking：正在找存過的熱點
void drawWifiScene(uint8_t scene, const char *label, bool guest, bool looking) {
  static unsigned long lastMs = 0;
  float t = (millis() % 6283185UL) * 0.001f, dt = min(0.1f, (millis() - lastMs) * 0.001f);
  lastMs = millis();
  if (scene == WS_BOOT || scene == WS_CONNECTING || scene == WS_DONE) pollBootTap();
  static char  heldLabel[36] = "";
  static bool  heldGuest = false, heldLooking = false;
  static uint8_t words = WS_NONE;                         // 上半部的圖示和字現在是哪一個畫面的
  static float   wordsA = 0.0f, born = 0.0f, pillOut = 1.0f;
  if (wifiShown == WS_NONE) { wifiShown = words = scene; dt = 0.0f; }
  if (scene != wifiShown && !wiping()) {
    if (sameWifiPlace(scene, wifiShown)) wifiShown = scene;
    else startWipe();
  }
  if (stepWipe(dt)) { wifiShown = words = scene; wordsA = 1.0f; pillOut = 0.0f; }
  if (wifiShown == scene && label) { strncpy(heldLabel, label, 35); heldGuest = guest; heldLooking = looking; }
  scene = wifiShown; label = heldLabel; guest = heldGuest; looking = heldLooking;
  float step = min(0.05f, dt);
  if (words != scene) { wordsA -= step * 5.5f; if (wordsA <= 0.0f) { wordsA = 0.0f; words = scene; } }
  else wordsA = min(1.0f, wordsA + step * 3.6f);
  born = min(1.0f, born + step * 2.2f);                   // 剛開機：從全黑慢慢亮起來
  bool wantPill = (scene == WS_BOOT || scene == WS_CONNECTING);
  pillOut += ((wantPill ? 0.0f : 1.0f) - pillOut) * min(1.0f, step * 9.0f);
  updateWifiFish(scene, dt);
  uint16_t cCyan = canvas.color565(110, 220, 255), cPink = canvas.color565(255, 165, 205), cGreen = canvas.color565(140, 240, 160);
  const int cx = VIEW_X0 + VIEW_W / 2, dy = -5;   // 對準透鏡中央
  memset(canvasBuf, 0, sizeof(canvasBuf));
  drawCleanWaterSurface(t);
  for (int i = 0; i < NUM_BLADES; i++) if (blades[i].isBackLayer) drawGrassBlade(blades[i], t);
  for (int i = 0; i < 7; i++) {                           // 慢慢往上冒的泡泡
    float up = fmodf(t * (16.0f + i * 3.0f) + i * 61.0f, 212.0f);
    canvas.drawCircle(VIEW_X0 + 12 + i * 32 + (int)(fastSin(t * 1.8f + i) * 4.0f), VIEW_Y1 - 4 - (int)up, 1 + i % 3, canvas.color565(54, 118, 150));
  }

  if (sameWifiPlace(scene, scene) && words == WS_BOOT) {
    drawWifiText("CyberTank", cx, 100 + dy, &fonts::FreeSansBold12pt7b, cCyan, true);
  } else if (scene != WS_SETUP && scene != WS_UPDATE) drawWifiStatus(words, label, cx, dy, t);
  if (sameWifiPlace(scene, scene)) dimRows(22, 146, wordsA * wordsA * (3.0f - 2.0f * wordsA));

  if (scene == WS_BOOT) {
    drawWifiFish(172.0f + dy + fastSin(t * 3.4f) * 2.0f, dt, t);                           // 在起點等著，和下一個畫面同一個位置
    for (int i = 0; i < NUM_BLADES; i++) if (!blades[i].isBackLayer) drawGrassBlade(blades[i], t);
  } else if (scene == WS_SETUP) {
    int lit = looking ? 1 + (int)(t * 3.0f) % 3 : 0;
    drawWifiIcon(cx, 62, lit, guest ? cGreen : cPink, guest, t, true);
    drawWifiText(guest ? "Phone joined!" : "WiFi setup", cx, 86, &fonts::FreeSansBold9pt7b, guest ? cGreen : cPink, true);
    if (guest) {
      drawWifiCard(94, "1", "Page will pop up", "Pick your WiFi", cGreen);
      drawWifiCard(131, "2", "No page? Open", "192.168.4.1", cGreen);
    } else if (label[0]) {
      drawWifiCard(94, "1", "Connects by itself", "Turn on hotspot", cCyan);
      drawWifiCard(131, "2", "New WiFi? Join", "CyberTank_Setup", cPink);
    } else {
      drawWifiCard(94, "1", "On your phone, join", "CyberTank_Setup", cPink);
      drawWifiCard(131, "2", "Then on the page", "Pick your WiFi", cCyan);
    }
    drawWifiPill("Tap to skip", cx, 170, t);
  } else if (scene == WS_UPDATE) {
    uint16_t cGold = canvas.color565(255, 214, 90), c = guest ? cGreen : cGold;
    int bob = iround(fastSin(t * 4.0f) * 2.0f);      // 往上的箭頭：上傳
    canvas.fillTriangle(cx, 38 + bob, cx - 13, 52 + bob, cx + 13, 52 + bob, c);
    cvFillRect(cx - 5, 52 + bob, 11, 10, c);
    cvFillRect(cx - 15, 67, 31, 3, c);
    drawWifiText(guest ? "Device joined!" : "Update", cx, 86, &fonts::FreeSansBold9pt7b, c, true);
    drawWifiCard(94, "1", "Phone or PC, join", "Fish_Update", c);
    drawWifiCard(131, "2", "In browser, open", "192.168.4.1", c);
    drawWifiPill("Tap to exit", cx, 170, t);
  } else {
    bool done = (scene == WS_DONE);
    float fy = 172.0f + dy;
    for (int i = 0; i < 11; i++) {                        // 路上的泡泡：游過去就吃掉
      int bx = VIEW_X0 + 54 + i * 14;
      if (bx < wifiFishX + 16.0f) continue;
      canvas.fillCircle(bx, (int)(fy + fastSin(t * 3.0f + i * 0.8f) * 2.0f), 2, canvas.color565(120, 205, 240));
    }
    if (wifiFishV > 45.0f) for (int i = 0; i < 5; i++) {  // 衝刺時尾巴後面的水花
      float u = fmodf(t * 3.0f + i * 0.2f, 1.0f);
      int bx = (int)(wifiFishX - 24.0f - u * 26.0f);
      if (bx > VIEW_X0 + 3) canvas.drawCircle(bx, (int)(fy + (i - 2) * 4.0f * (0.5f + u)), 1 + (i & 1), canvas.color565((int)(150 - 90 * u), (int)(225 - 120 * u), (int)(255 - 110 * u)));
    }
    drawWifiFish(fy + fastSin(t * 3.4f) * 2.0f, dt, t);
    if (done && wifiFishX >= WIFI_FISH_END - 1.0f) {      // 到終點：旁邊閃幾顆星星
      static const int8_t SX[3] = {-26, -8, 17}, SY[3] = {-18, -25, -21};
      for (int k = 0; k < 3; k++) drawDiamondStar((int)WIFI_FISH_END + SX[k], (int)fy + SY[k], 2 + (((int)(t * 6.0f) + k) & 1) * 2, TFT_WHITE, canvas.color565(255, 214, 80));
    }
    for (int i = 0; i < NUM_BLADES; i++) if (!blades[i].isBackLayer) drawGrassBlade(blades[i], t);
  }
  if (pillOut < 0.97f && sameWifiPlace(scene, scene)) drawWifiPill("Tap to update", cx, 197 + (int)(pillOut * 30.0f), t);
  if (born < 1.0f) dimRows(VIEW_Y0 - 9, VIEW_Y1 + 9, born * born * (3.0f - 2.0f * born));
  drawWipe(t);
  drawTestBadge();
  presentCanvas();
}

// 換到另一個畫面，過場播完才回來：後面要做會停住畫面的事（開 AP、關 WiFi）之前用
void gotoWifiScene(uint8_t scene, const char *label) {
  do { drawWifiScene(scene, label, false, false); delay(5); } while (wiping() || wifiShown != scene);
}

// 讓海水把畫面全部蓋住就停在那裡；之後由 loop() 接著把水退掉，露出魚缸
void coverWifiScreen() {
  while (wiping()) { drawWifiScene(wifiShown, nullptr, false, false); delay(5); }
  startWipe();
  while (wipePos < 0.5f) { drawWifiScene(wifiShown, nullptr, false, false); delay(5); }
}

// 連上之後對時：畫面繼續動，最多等 5 秒
void performNtpSync(const char *label) {
  configTime(8 * 3600, 0, "pool.ntp.org", "time.google.com");
  unsigned long startMs = millis(), arriveMs = startMs;
  while (millis() - startMs < 5000UL && !bootTapped) {
    if (time(nullptr) > 1700000000L) timeSynced = true;
    if (wifiFishX < WIFI_FISH_END - 1.0f) arriveMs = millis();
    if (timeSynced && millis() - arriveMs >= 700UL) break;   // 魚游到終點、星星閃一下才進魚缸
    drawWifiScene(WS_DONE, label, false, false);
    delay(15);
  }
}

// 手機上看到的網頁：深海配色，首頁只有一顆按鈕
static const char WIFI_PAGE_CSS[] =
  "<style>body{margin:0;min-height:100vh;background:linear-gradient(#0b4a75,#052238 60%,#03141f) fixed;color:#e8f7ff;font-family:-apple-system,Roboto,sans-serif}"
  ".wrap{display:block;box-sizing:border-box;max-width:400px;margin:0 auto;padding:36px 22px}"
  "h1{text-align:center;font-size:2rem;margin:0 0 14px;color:#7fe3ff}h1:before{content:'\\1F420';display:block;font-size:3.6rem}h3{display:none}"
  "section{text-align:center;color:#a9cfe2;padding:0;margin:0;line-height:1.5}"
  "button{background:linear-gradient(#49d3ff,#1a9be0);border-radius:16px;line-height:3.2rem;font-weight:700;margin-top:14px;box-shadow:0 4px 14px #0006}"
  "button.D{background:linear-gradient(#ffc94d,#f08a24)}button[name=refresh]{background:#12486a;box-shadow:none;font-weight:400}"
  ".wrap>div:not(.msg){background:#0d3a57;border-radius:14px;padding:13px 14px;margin:8px 0}a,a:hover{color:#fff;text-decoration:none}small a{color:#a9cfe2;font-weight:400}.q{filter:invert(1)}"
  "input{background:#06273d;border:1px solid #2b6f96;border-radius:12px;color:#fff;padding:13px;font-size:1rem}input[type=file]{width:100%;margin:12px 0;border:2px dashed #2b6f96}input[type=checkbox]{margin:10px 6px 0 2px}"
  "label{color:#a9cfe2;font-size:.95rem}.msg{background:#0d3a57;border:0;border-left:5px solid #49d3ff;border-radius:14px;line-height:1.5}.msg.D{border-left-color:#ff7b7b}br+br,hr{display:none}</style>";
static const char WIFI_PAGE_HOME[] =
  "<style>.msg:not(.D){display:none}</style><section>Connect your fish tank to WiFi<br>so it knows the time and holidays.</section>"
  "<form action='/wifi' method='get'><button>Connect WiFi</button></form>";
static const char UPDATE_PAGE_HOME[] =
  "<style>.msg{display:none}</style><section>Choose the new .bin file.<br>Your fish will be kept.</section>"
  "<form action='/update' method='get'><button>Update</button></form>";

// ---- 寫入新韌體 ----
// 不用函式庫的 Update：它每 64KB 一次擦一大塊，擦的時候整顆晶片（連畫面）都停住。
// 這裡一次只處理 4KB，而且在等人選檔案的時候就先把空間擦好；動畫由另一個工作畫，不用等網路
const size_t OTA_SEC = 4096;
static const esp_partition_t *otaPart = nullptr;
static uint8_t    *otaBuf = nullptr, otaHead[16];
static size_t      otaLen = 0, otaPos = 0, otaErased = 0, otaTotal = 1;
static const char *otaErr = nullptr;
static volatile bool otaAnim = false, otaAnimDone = true;

// 把下一個 4KB 擦乾淨；本來就是空的就跳過。回傳 true = 真的擦了（會停約 0.05 秒）
bool otaEraseNext() {
  uint32_t w[64];
  bool blank = true;
  for (size_t o = 0; o < OTA_SEC && blank; o += sizeof(w)) {
    if (esp_partition_read(otaPart, otaErased + o, w, sizeof(w)) != ESP_OK) blank = false;
    for (int i = 0; i < 64 && blank; i++) blank = (w[i] == 0xFFFFFFFFUL);
  }
  if (!blank && esp_partition_erase_range(otaPart, otaErased, OTA_SEC) != ESP_OK) otaErr = "Could not erase the flash.";
  otaErased += OTA_SEC;
  return !blank;
}

void otaFlush() {
  if (otaErr || !otaLen) return;
  if (otaPos + otaLen > otaPart->size) { otaErr = "This file is too big."; return; }
  size_t skip = 0;
  if (otaPos == 0) {
    // 開頭要是 ESP32-C3 的程式（0xE9、晶片 5、程式描述的記號），傳錯檔案就不寫
    static const uint8_t DESC[4] = {0x32, 0x54, 0xCD, 0xAB};
    if (otaLen < 64 || otaBuf[0] != 0xE9 || otaBuf[12] != 5 || memcmp(otaBuf + 32, DESC, 4) != 0) { otaErr = "This is not a fish tank .bin file."; return; }
    skip = sizeof(otaHead);                               // 最前面 16 位元組最後才寫：傳到一半斷掉也不會被拿去開機
    memcpy(otaHead, otaBuf, skip);
  }
  while (!otaErr && otaErased < otaPos + otaLen) otaEraseNext();
  while (otaLen & 15) otaBuf[otaLen++] = 0xFF;
  if (!otaErr && esp_partition_write(otaPart, otaPos + skip, otaBuf + skip, otaLen - skip) != ESP_OK) otaErr = "Could not write the flash.";
  otaPos += otaLen;
  otaLen = 0;
}

void otaAnimTask(void *) {
  while (otaAnim) { drawWifiScene(WS_FLASHING, "Keep power on", false, false); vTaskDelay(pdMS_TO_TICKS(12)); }
  otaAnimDone = true;
  vTaskDelete(NULL);
}
void otaStopAnim() {
  otaAnim = false;
  while (!otaAnimDone) delay(2);
}

void otaBegin(size_t total) {
  otaStopAnim();
  otaErr = nullptr; otaLen = otaPos = 0; flashFrac = 0.0f;
  otaTotal = max((size_t)1, total);
  if (!otaBuf) otaBuf = (uint8_t *)malloc(OTA_SEC);
  if (!otaPart) { otaErr = "This board needs a USB upload with partitions.csv first."; return; }
  if (!otaBuf) { otaErr = "Not enough memory."; return; }
  otaAnim = true; otaAnimDone = false;
  if (xTaskCreate(otaAnimTask, "otaAnim", 8192, NULL, 1, NULL) != pdPASS) { otaAnim = false; otaAnimDone = true; }
}

void otaWrite(const uint8_t *data, size_t n) {
  while (n && !otaErr) {
    size_t k = min(n, OTA_SEC - otaLen);
    memcpy(otaBuf + otaLen, data, k);
    otaLen += k; data += k; n -= k;
    if (otaLen == OTA_SEC) otaFlush();
  }
  flashFrac = min(1.0f, (otaPos + otaLen) / (float)otaTotal);
  static unsigned long lastMs = 0;
  if (!otaAnim && millis() - lastMs >= 60UL) { lastMs = millis(); drawWifiScene(WS_FLASHING, "Keep power on", false, false); }   // 記憶體不夠開工作時，改在這裡畫
}

// 全部收完：檢查整個檔案沒壞，才設成下次開機用的程式
void otaEnd() {
  otaFlush();
  if (!otaErr && otaPos == 0) otaErr = "No file was chosen.";
  if (!otaErr && esp_partition_write(otaPart, 0, otaHead, sizeof(otaHead)) != ESP_OK) otaErr = "Could not write the flash.";
  if (!otaErr && esp_ota_set_boot_partition(otaPart) != ESP_OK) otaErr = "The file is damaged. Please try again.";
}

// 韌體更新：開機畫面點一下進來，家裡的 WiFi 開著也沒關係。手機或電腦連 Fish_Update，用瀏覽器上傳 .bin
void runUpdatePortal() {
  gotoWifiScene(WS_UPDATE, "");
  WiFi.disconnect(false, false);
  WiFiManager wm;
  wm.setDebugOutput(false);
  wm.setConfigPortalBlocking(false);
  wm.setTitle("Fish Update");
  wm.setCustomHeadElement(WIFI_PAGE_CSS);
  const char *menu[] = {"custom"};
  wm.setCustomMenuHTML(UPDATE_PAGE_HOME);
  wm.setMenu(menu, 1);
  flashFrac = 0.0f;
  otaPart = esp_ota_get_next_update_partition(NULL);
  if (otaPart == esp_ota_get_running_partition()) otaPart = nullptr;   // 只有一個程式區時會拿到正在跑的自己，絕對不能擦
  otaErased = 0;
  const size_t prep = otaPart ? min((size_t)otaPart->size, (size_t)ESP.getSketchSize() + 65536) : 0;   // 先擦這麼多，不夠的邊寫邊擦
  wm.setWebServerCallback([&wm]() {                       // 比 WiFiManager 自己的更早登記，所以會用這一個
    wm.server->on("/u", HTTP_POST, [&wm]() {
      String page = String("<!DOCTYPE html><html><head><meta charset='UTF-8'><meta name='viewport' content='width=device-width,initial-scale=1'>") + WIFI_PAGE_CSS +
                    "</head><body><div class='wrap'><h1>" + (otaErr ? "Update failed" : "Update done") + "</h1><section>" +
                    (otaErr ? otaErr : "Your fish tank is restarting.") + "</section></div></body></html>";
      wm.server->send(200, "text/html", page);
      if (otaErr) { otaStopAnim(); otaErased = 0; return; }                                // 失敗：回到 Update 畫面，可以再傳一次
      delay(1300);                                        // 讓網頁送完、魚游到終點
      otaStopAnim();
      coverWifiScreen();
      ESP.restart();
    }, [&wm]() {
      HTTPUpload &up = wm.server->upload();
      if      (up.status == UPLOAD_FILE_START)   otaBegin(wm.server->clientContentLength());
      else if (up.status == UPLOAD_FILE_WRITE)   otaWrite(up.buf, up.currentSize);
      else if (up.status == UPLOAD_FILE_END)     otaEnd();
      else if (up.status == UPLOAD_FILE_ABORTED) { otaErr = "The upload was interrupted."; otaStopAnim(); otaErased = 0; }
    });
  });
  wm.startConfigPortal("Fish_Update");

  bool armed = false, was = false;
  unsigned long downAt = 0, eraseAt = millis();
  while (true) {
    wm.process();                                         // 更新成功會自己重新開機
    if (otaErased < prep && millis() - eraseAt >= 130UL) { otaEraseNext(); eraseAt = millis(); }
    drawWifiScene(WS_UPDATE, "", WiFi.softAPgetStationNum() > 0, false);
    bool down = isInputDown();
    if (!armed) armed = !down;
    else if (down && !was) downAt = millis();
    else if (!down && was && millis() - downAt >= 40UL) break;
    was = armed && down;
    delay(5);
  }
  gotoWifiScene(WS_BOOT, "");
  wm.stopConfigPortal();
  free(otaBuf); otaBuf = nullptr;
  WiFi.mode(WIFI_STA);
}

// 連存過的熱點：先看附近有沒有（約 2 秒），找到才出現 Connecting。沒存過時也停 2 秒，讓人有機會點進更新
bool connectSavedWifi(const wifi_config_t &conf, bool hasSaved, char *label) {
  unsigned long startMs = millis();
  if (!hasSaved) {
    while (millis() - startMs < 2000UL && !bootTapped) { drawWifiScene(WS_BOOT, label, false, false); delay(10); }
    return false;
  }
  char ssidBuf[33];
  memcpy(ssidBuf, conf.sta.ssid, 32);
  ssidBuf[32] = '\0';
  makeWifiLabel(ssidBuf, label);

  WiFi.scanNetworks(true, false, false, 150, 0, ssidBuf);
  int found = WIFI_SCAN_RUNNING;
  while (found == WIFI_SCAN_RUNNING && millis() - startMs < 5000UL) {                       // 點了也等掃描做完，免得掃到一半切換模式
    drawWifiScene(WS_BOOT, label, false, false);
    delay(10);
    found = WiFi.scanComplete();
  }
  WiFi.scanDelete();
  if (found <= 0 || bootTapped) return false;

  WiFi.begin();
  startMs = millis();
  while (millis() - startMs < 7000UL && !bootTapped) {
    if (WiFi.status() == WL_CONNECTED) { performNtpSync(label); return true; }
    drawWifiScene(WS_CONNECTING, label, false, false);
    delay(10);
  }
  return false;
}

void runBootWifiSync() {
  WiFi.mode(WIFI_STA);
  WiFi.setTxPower(WIFI_POWER_8_5dBm);

  wifi_config_t conf;
  memset(&conf, 0, sizeof(conf));
  bool hasSaved = (esp_wifi_get_config(WIFI_IF_STA, &conf) == ESP_OK) && (conf.sta.ssid[0] != '\0');
  bool connected = false;
  char label[36] = "";
  canvas.setClipRect(VIEW_X0, VIEW_Y0, VIEW_W, VIEW_H);

  while (true) {
    bootTapped = bootTapArmed = false;
    connected = connectSavedWifi(conf, hasSaved, label);
    if (!bootTapped) break;
    runUpdatePortal();                                    // 離開更新界面後，再照平常開機連一次
  }

  if (!connected) {
    // 不用長按：進入未連線狀態就直接開啟配網 AP，短按一樣可跳過直接進魚缸
    gotoWifiScene(WS_SETUP, label);
    WiFiManager wm;
    wm.setDebugOutput(false);
    wm.setConfigPortalBlocking(false);
    wm.setTitle("CyberTank");
    wm.setCustomHeadElement(WIFI_PAGE_CSS);
    const char *menu[] = {"custom"};                      // 首頁只留 Connect WiFi
    wm.setCustomMenuHTML(WIFI_PAGE_HOME);
    wm.setMenu(menu, 1);
    wm.startConfigPortal("CyberTank_Setup");

    bool pWasDown = true;                                 // 連線中就按著的那一下不算，放開之後再按才跳過
    unsigned long pDownAt = millis();
    bool armed = false;
    // 停在這個畫面時也繼續找存過的熱點：每 12 秒找 5 秒。手機正連著配網 AP 時不找，免得它斷線
    bool trying = false;
    unsigned long tryAt = millis();
    while (true) {
      bool guest = WiFi.softAPgetStationNum() > 0;
      if (hasSaved) {
        if (!trying && !guest && millis() - tryAt >= 7000UL)     { WiFi.begin(); trying = true; tryAt = millis(); }
        else if (trying && WiFi.status() != WL_CONNECTED && (guest || millis() - tryAt >= 5000UL)) { esp_wifi_disconnect(); trying = false; tryAt = millis(); }
      }
      bool portalDone = wm.process();
      if (WiFi.status() == WL_CONNECTED) {
        wm.stopConfigPortal();
        makeWifiLabel(WiFi.SSID().c_str(), label);
        performNtpSync(label);
        break;
      }
      if (portalDone) break;
      drawWifiScene(WS_SETUP, label, guest, trying);
      bool pDown = isInputDown();
      unsigned long pNow = millis();
      if (!pDown && !armed) armed = true;
      else if (pDown && !pWasDown) pDownAt = pNow;
      else if (!pDown && pWasDown && (pNow - pDownAt >= 40UL)) {
        coverWifiScreen();
        wm.stopConfigPortal();
        break; // 短按跳過連線直接啟動魚缸
      }
      pWasDown = pDown;
      delay(5);
    }
  }
  if (esp_wifi_get_config(WIFI_IF_STA, &conf) == ESP_OK && conf.sta.ssid[0] != '\0') hasSaved = true;   // 剛剛才在配網頁面存的也算
  wifiSaved = hasSaved;
  if (wipePos != 0.5f) coverWifiScreen();                 // 關 WiFi、讀存檔會停一下，藏在水裡
  WiFi.disconnect(true, false);
  WiFi.mode(WIFI_OFF);
  delay(120);
  esp_wifi_stop();
  esp_wifi_deinit();
  delay(120);
}

// 開機時沒對到時間（熱點還沒開、或按了跳過）：之後在背景自己重試，連上、對好時間就關掉 WiFi。
// 每次只看一眼就回去畫圖，不會停住畫面。前 10 次每 30 秒試一次，之後每 3 分鐘
void updateWifiRetry() {
  static uint8_t state = 0, tries = 0;                    // 0 = 等下一次、1 = 連線中、2 = 對時中、3 = 正在關
  static unsigned long since = 0;
  unsigned long now = millis();
  if (state == 0) {
    if (timeSynced || !wifiSaved || now - since < (tries < 10 ? 30000UL : 180000UL)) return;
    since = now;
    wifiTrying = true; presentStep(true); sendReady();    // 先把背景傳送的記憶體讓出來
    if (ESP.getFreeHeap() < 58000 || ESP.getMaxAllocHeap() < 30000) { wifiTrying = false; return; }                 // 記憶體不夠時先不開，下次再看
    if (tries < 10) tries++;
    wifi_init_config_t cfg = WIFI_INIT_CONFIG_DEFAULT();  // 開機後已經整個關掉，要自己重新初始化（設定和 Arduino 核心一樣）
    cfg.static_tx_buf_num = 0; cfg.dynamic_tx_buf_num = 32; cfg.tx_buf_type = 1;
    cfg.cache_tx_buf_num = 4;  cfg.static_rx_buf_num = 4;   cfg.dynamic_rx_buf_num = 32;
    if (esp_wifi_init(&cfg) != ESP_OK) { wifiTrying = false; return; }
    WiFi.mode(WIFI_STA);
    WiFi.setTxPower(WIFI_POWER_8_5dBm);
    WiFi.begin();
    state = 1;
  } else if (state == 1 && WiFi.status() == WL_CONNECTED) {
    configTime(8 * 3600, 0, "pool.ntp.org", "time.google.com");
    state = 2; since = now;
  } else if (state == 3) {
    if (now - since < 150UL) return;                      // 等斷線的通知處理完才能拆
    esp_wifi_stop();
    esp_wifi_deinit();
    state = 0; since = now; wifiTrying = false;
  } else {
    if (state == 2 && time(nullptr) > 1700000000L) timeSynced = true;
    if (timeSynced || now - since >= (state == 1 ? 10000UL : 12000UL)) {
      WiFi.disconnect(true, false);
      WiFi.mode(WIFI_OFF);
      state = 3; since = now;
    }
  }
}

// ================= 按鍵＋觸控：短按餵食 / 長按 6 秒重置 =================
// 過場的水把畫面全部蓋住時呼叫：存檔、初始化這些會頓一下的事都藏在這裡
void applyWipeAction() {
  if (wipeAction == 2) {
    resetEcosystem();
  } else if (wipeAction == 4) {
    endBdayParty();
  }
  wipeAction = 0;
  lastUpdateMs = millis();
}

void handleButton() {
  bool isDown = isInputDown();
  unsigned long now = millis();

  if (isDown && !btnWasDown) {
    btnDownTime = now;
    longPress = false;
    resetHandled = false;
  } else if (isDown && !longPress && (now - btnDownTime >= 1500)) {
    longPress = true;                             // 按太久就不算短按，放開時不餵食
  } else if (isDown && !resetHandled && (now - btnDownTime >= 6000)) {
    resetHandled = true;
    wipeAction = 2;
    if (wipePos >= 0.5f) wipePos = -1.0f;                 // 剛好還在收尾就重新開始一波
    startWipe();
  } else if (!isDown && btnWasDown) {
    if (!longPress && !resetHandled && (now - btnDownTime >= 40)) {
      if (bdayTap()) {}
      else if (eggTap) { eggTap = false; emptySinceMs = (millis() - 4000UL) | 1; }   // 去拿蛋，不用再等
      else dropFood();
    }
  }
  btnWasDown = isDown;
}

// ================= 求偶交配系統 =================
// ================= 限定魚的日曆：節日和季節分開看 =================
const uint8_t LIM_NONE = 0xFF;
bool lunarNear(const struct tm &now, const int8_t (*tab)[2]) {   // 2027～2035 每年的月、日
  for (int k = 0; k < 9; k++) if (abs(now.tm_year + 1900 - (2027 + k)) <= 1) {
    struct tm cur = now, tgt = {}; cur.tm_hour = tgt.tm_hour = 12; cur.tm_min = cur.tm_sec = 0; cur.tm_isdst = tgt.tm_isdst = -1;
    tgt.tm_year = 127 + k; tgt.tm_mon = tab[k][0] - 1; tgt.tm_mday = tab[k][1];
    double d = difftime(mktime(&cur), mktime(&tgt)) / 86400.0;
    if (d >= -3.0 && d <= 2.0) return true;
  }
  return false;
}
void easterDate(int y, int &mon, int &day) {                      // 復活節每年都不同，用公式算
  int a = y % 19, b = y / 100, c = y % 100, d = b / 4, e = b % 4, g = (8 * b + 13) / 25, h = (19 * a + b - d - g + 15) % 30, i = c / 4, k = c % 4, l = (32 + 2 * e + 2 * i - h - k) % 7, m = (a + 11 * h + 22 * l) / 451;
  mon = (h + l - 7 * m + 114) / 31; day = (h + l - 7 * m + 114) % 31 + 1;
}
uint8_t holidayForDate(const struct tm &d) {
  static const int8_t CNY[9][2] = {{2, 6}, {1, 26}, {2, 13}, {2, 3}, {1, 23}, {2, 11}, {1, 31}, {2, 19}, {2, 8}};
  static const int8_t LAMP[9][2] = {{2, 20}, {2, 9}, {2, 27}, {2, 17}, {2, 6}, {2, 25}, {2, 14}, {3, 5}, {2, 22}};
  static const int8_t BOAT[9][2] = {{6, 9}, {5, 28}, {6, 16}, {6, 5}, {6, 24}, {6, 12}, {6, 1}, {6, 20}, {6, 10}};
  static const int8_t MOON[9][2] = {{9, 15}, {10, 3}, {9, 22}, {9, 12}, {10, 1}, {9, 19}, {9, 8}, {9, 27}, {9, 16}};
  int em, ed; easterDate(d.tm_year + 1900, em, ed);
  if (isWithinHolidayWindow(d, 12, 25)) return SP_ICE;
  if (isWithinHolidayWindow(d, 1, 1) || lunarNear(d, CNY)) return SP_FORTUNE;
  if (lunarNear(d, LAMP)) return SP_SKYLAMP;
  if (isWithinHolidayWindow(d, em, ed)) return SP_EGGFISH;
  if (lunarNear(d, BOAT)) return SP_DRAGONBOAT;
  if (lunarNear(d, MOON)) return SP_RABBIT;
  if (isWithinHolidayWindow(d, 10, 31)) return SP_SKELETON;
  return LIM_NONE;
}
uint8_t seasonForDate(const struct tm &d) { int m = d.tm_mon + 1; return m >= 3 && m <= 5 ? SP_KOI : m >= 6 && m <= 8 ? SP_FIREFLY : m >= 9 && m <= 11 ? SP_MAPLE : SP_SNOW; }
void limitedToday(uint8_t &holiday, uint8_t &season) {            // 還沒對過時就不知道日期，先不出限定魚
  static uint8_t h = LIM_NONE, q = LIM_NONE; static bool ready = false; static unsigned long at = 0;
  holiday = season = LIM_NONE;
  if (!timeSynced) return;
  if (!ready || millis() - at > 10000UL) { time_t now = time(nullptr); if (now < 1700000000L) return; struct tm d; localtime_r(&now, &d); h = holidayForDate(d); q = seasonForDate(d); at = millis(); ready = true; }
  holiday = h; season = q;
}

int countNormalFish() {                                           // 普通魚和季節魚，不算節日魚，最多 MAX_POP
  int c = 0;
  for (int i = 0; i < MAX_FISH; i++) if (fishes[i].active && !fishes[i].corpse && !isHolidaySpecies(fishes[i].species)) c++;
  for (int i = 0; i < MAX_EGGS; i++) if (eggs[i].active && !isHolidaySpecies(eggs[i].species)) c++;
  return c;
}
// 同一個節日前後最多差幾天，離上次拿超過 10 天就是另一個節日（新年和農曆新年是同一種魚，但差得更遠）
inline uint32_t holDay() { return (uint32_t)(time(nullptr) / 86400); }
bool holidayTaken(uint8_t sp) { return holTaken && (holTaken >> 24) == sp && abs((int)holDay() - (int)(holTaken & 0xFFFFFF)) <= 10; }
// 節日魚的位子空著嗎？是的話回傳今天是哪一種。上一個節日的魚還在的話，outOld 就是要讓位的那一條
uint8_t holidayOpen(int &outOld) {
  uint8_t sp, season; limitedToday(sp, season); outOld = -1;
  if (sp == LIM_NONE || holidayTaken(sp)) return LIM_NONE;
  for (int i = 0; i < MAX_EGGS; i++) if (eggs[i].active && isHolidaySpecies(eggs[i].species)) return LIM_NONE;
  for (int i = 0; i < MAX_FISH; i++) if (fishes[i].active && !fishes[i].corpse && isHolidaySpecies(fishes[i].species)) {
    uint8_t q = fishes[i].species; if (q == SP_SANTA) q = SP_ICE; if (q == SP_NIAN) q = SP_FORTUNE;     // 聖誕、新年各有兩種，算同一個節日
    if (q == sp || fishes[i].dying || outOld >= 0) return LIM_NONE;
    outOld = i;
  }
  return sp;
}

// 節日魚不用交配：節日期間只要還沒拿過，螃蟹就會從石洞裡拿出牠的蛋。拿不成（有鯊魚、正在忙）就一直再試
const float HOLIDAY_EGG_WAIT = DEMO_FAST_MODE ? 15.0f : 20.0f;
float holidayWait = HOLIDAY_EGG_WAIT;
void beginHolidayEgg() {
  int old; uint8_t sp = holidayOpen(old); const uint8_t kind = sp; crab.targetBlade = -1;
  if (sp == SP_ICE && random(0, 2)) sp = SP_SANTA;                // 聖誕和新年各有兩種，隨機出一種
  if (sp == SP_FORTUNE && random(0, 2)) sp = SP_NIAN;
  int slot = -1; for (int i = 0; i < MAX_EGGS && slot < 0; i++) if (!eggs[i].active) slot = i;
  if (slot < 0 || sp == LIM_NONE) { crab.mode = CRAB_LEAVE_HOME; return; }
  if (old >= 0) limLeave = old;                                   // 上一個節日的魚先游走
  RGB b, s, f; getSpeciesPalette(sp, 0, b, s, f);
  layEgg(getStarterEggX(slot), VIEW_Y1 - 15, chooseBalancedGender(), sp, 0, 1, b, s, f, EGG_HATCH_SEC);
  holTaken = ((uint32_t)kind << 24) | (holDay() & 0xFFFFFF);
  crab.mode = CRAB_DELIVER_EGGS; crabEggDir = -1.0f; crab.x = CRAB_GRAB_X; crab.vx = crabEggDir * 0.62f;
  crabSolo = slot; crabEggs = 1; crabEggPut = -CRAB_SOLO_SEC; updateEggDelivery(0.0f, 0.0f);
}
void updateHolidayEgg(float dt) {
  int old, a, b;
  if (countTotalPopulation() == 0 || holidayOpen(old) == LIM_NONE) { holidayWait = HOLIDAY_EGG_WAIT; return; }
  holidayWait -= dt; if (holidayWait > 0.0f) return;
  bool atHome = (crab.mode >= CRAB_GO_HOME && crab.mode <= CRAB_HOME_REST);
  if (!crab.active || crab.dying || crabRide || corpseCrab.active || sharkOn || getNewYearShowState(a, b) != 0 || !(crab.mode < CRAB_SEEK_FISH || atHome)) { holidayWait = 3.0f; return; }
  for (auto &f : fishes) if (f.active && f.corpse) { holidayWait = 5.0f; return; }
  crab.mode = atHome ? CRAB_FIND_EGGS : CRAB_FETCH_EGGS; crab.targetBlade = -1; holidayWait = 40.0f;
}
void layMatingEggs(const Fish &m, const Fish &f) {
  uint8_t holiday, season; limitedToday(holiday, season); uint16_t gen = max(m.generation, f.generation) + 1;
  int want = min(MAX_POP - countNormalFish(), (int)random(1, 3));
  for (int k = 0; k < want; k++) {
    uint8_t sp, var = 0; RGB b, s, fn; bool have = (season == LIM_NONE);
    for (int i = 0; i < MAX_FISH; i++) if (fishes[i].active && !fishes[i].corpse && isSeasonSpecies(fishes[i].species)) have = true;
    for (int i = 0; i < MAX_EGGS; i++) if (eggs[i].active && isSeasonSpecies(eggs[i].species)) have = true;
    if (!have && random(0, 100) < 30) { sp = season; getSpeciesPalette(sp, 0, b, s, fn); }      // 當季才生得出來，一次只有一條
    else decideOffspringTraits(m, f, sp, var, b, s, fn);
    layEgg(f.x + (k == 0 ? -6.0f : 7.0f), f.y + 6.0f, chooseBalancedGender(), sp, var, gen, b, s, fn, EGG_HATCH_SEC + k * (DEMO_FAST_MODE ? 2.0f : 300.0f));
  }
}

// ================= 鯊魚嘉賓：偶爾從畫面外游進來追魚，不會真的吃掉 =================
Fish  shark;
float sharkWait  = 0.0f, sharkT = 0.0f, sharkPick = 0.0f;
int   sharkPrey  = -1;
float sharkScare[MAX_FISH];
const float SHARK_HUNT_SEC = 12.0f;
void resetSharkWait() { sharkWait = DEMO_FAST_MODE ? 50.0f + random(0, 40) : 600.0f + random(0, 600); }
void startShark() {
  float dir = random(0, 2) ? 1.0f : -1.0f;
  shark = Fish{}; shark.active = true; shark.species = SP_SHARK; getSpeciesPalette(SP_SHARK, 0, shark.body, shark.stripe, shark.fin);
  shark.maxAge = 100.0f; shark.age = 50.0f; shark.fullness = 90.0f; shark.effort = 0.7f;
  shark.x = dir > 0 ? VIEW_X0 - 44.0f : VIEW_X1 + 44.0f; shark.y = VIEW_Y0 + 80.0f + random(0, 50); shark.vx = shark.targetVx = dir * 1.1f; shark.turnScale = dir;
  for (int k = 0; k < 8; k++) shark.spine[k] = dir;
  sharkOn = true; sharkT = 0.0f; sharkPrey = -1; sharkPick = 1.2f;
  for (int i = 0; i < MAX_FISH; i++) sharkScare[i] = 0.0f;
}
void updateShark(float dt, float step) {
  if (!sharkOn) {
    if (sharkWait <= 0.0f) resetSharkWait();
    sharkWait -= dt;
    if (sharkWait > 0.0f) return;
    int a = 0, b = 0; bool ok = !mating.active && !crabEggs && getNewYearShowState(a, b) == 0 && dgAct != DA_GALAXY && dgAct != DA_HOLE && dgAct != DA_GATE; int prey = 0;
    for (int i = 0; i < MAX_FISH; i++) { const Fish &f = fishes[i]; if (!f.active) continue; if (f.dying || f.corpse) ok = false; else if (!f.sleeping && f.species != SP_DRAGON && getLifeStage(f) >= 2) prey++; }
    for (int i = 0; i < MAX_FOOD; i++) if (foods[i].active) ok = false;
    if (ok && prey > 0) startShark(); else sharkWait = 20.0f;     // 大家在睡覺或忙，等一下再來
    return;
  }
  Fish &f = shark; sharkT += dt; sharkPick -= dt;
  bool leaving = sharkT > SHARK_HUNT_SEC;
  if (!leaving && sharkPick <= 0.0f) {                            // 每幾秒換一條最近的來追
    sharkPick = 3.5f; float best = 1e9f; sharkPrey = -1;
    for (int i = 0; i < MAX_FISH; i++) { const Fish &p = fishes[i]; if (!p.active || p.dying || p.corpse || p.sleeping || p.species == SP_DRAGON || iceHold[i] > 0.0f || hitT[i] > 0.0f) continue; float d = fabsf(p.x - f.x) + fabsf(p.y - f.y) + ((p.x - f.x) * f.targetVx < 0 ? 60 : 0); if (d < best) { best = d; sharkPrey = i; } }
  }
  float ty = f.y, spd = 1.15f;
  if (leaving) f.targetVx = (f.targetVx >= 0 ? 1.0f : -1.0f) * 1.5f;
  else if (sharkPrey >= 0 && fishes[sharkPrey].active) {
    const Fish &p = fishes[sharkPrey]; float dx = p.x - f.x, d = sqrtf(dx * dx + (p.y - f.y) * (p.y - f.y));
    spd = d < 46.0f ? 0.75f : 1.35f; ty = p.y;                    // 快追到時慢半拍，讓魚溜走
    if (fabsf(dx) > 40.0f || dx * f.targetVx > 0) f.targetVx = (dx >= 0 ? 1.0f : -1.0f) * spd; else f.targetVx = (f.targetVx >= 0 ? 1.0f : -1.0f) * spd;
  }
  if (!leaving) { if (f.x > VIEW_X1 - 34 && f.targetVx > 0) f.targetVx = -spd; if (f.x < VIEW_X0 + 34 && f.targetVx < 0 && sharkT > 2.0f) f.targetVx = spd; }
  swimAlongSpine(f, 0.07f, step); f.x += f.vx * step;
  float oldY = f.y; ty = constrain(ty, WATER_SURFACE_Y + 34.0f, (float)(VIEW_Y1 - 52)); f.y += constrain((ty - f.y) * 0.03f, -0.75f, 0.75f) * step;
  if (step > 0) f.vy += ((f.y - oldY) / step - f.vy) * min(1.0f, 0.15f * step);
  f.pitch += (constrain(f.vy * 0.5f, -0.35f, 0.35f) - f.pitch) * min(1.0f, 0.08f * step);
  f.effort += ((leaving ? 0.6f : 0.95f) - f.effort) * min(1.0f, 0.08f * step); f.tailPhase += 0.24f * step; if (f.tailPhase > 125.66371f) f.tailPhase -= 125.66371f;
  float want = f.targetVx >= 0 ? 1.0f : -1.0f; f.turnScale += constrain(want - f.turnScale, -2.6f * dt, 2.6f * dt);
  float pass = min(0.9f, 0.25f * step); for (int k = 7; k > 0; k--) f.spine[k] += (f.spine[k - 1] - f.spine[k]) * pass; f.spine[0] = f.turnScale; rollTurnSide(f);
  if (chance(26)) spawnBubbleAt(f.x, f.y, false);
  if (leaving && (f.x < VIEW_X0 - 46 || f.x > VIEW_X1 + 46)) { sharkOn = false; resetSharkWait(); }
}
// 鯊魚靠近了就轉頭快逃；牆邊改往上或往下鑽
void fleeShark(Fish &f, int i, float dt) {
  if (!sharkOn || f.species == SP_DRAGON) return;
  if (sharkScare[i] > 0.0f) { sharkScare[i] -= dt; f.effort = min(1.0f, f.effort + dt * 2); return; }
  float dx = f.x - shark.x, dy = f.y - shark.y;
  if (dx * dx + dy * dy > 74.0f * 74.0f) return;
  float dir = dx >= 0 ? 1.0f : -1.0f; if (f.x > VIEW_X1 - 54) dir = -1.0f; if (f.x < VIEW_X0 + 54) dir = 1.0f;
  float up = f.y < WATER_SURFACE_Y + 60 ? 1.0f : f.y > VIEW_Y1 - 70 ? -1.0f : dy >= 0 ? 1.0f : -1.0f;
  f.targetVx = dir * 1.75f; f.climb = 1.15f; f.depthGoal = constrain(f.baseY + up * 64.0f, WATER_SURFACE_Y + 26.0f, (float)(VIEW_Y1 - 46)); f.roamTimer = 1.3f; sharkScare[i] = 0.9f;
  if (chance(3)) spawnBubbleAt(f.x, f.y, false);
}

// ================= 限定魚每一幀的更新 =================
void updateLimited(float dt) {
  if (limLeave >= 0 && (!fishes[limLeave].active || fishes[limLeave].dying || fishes[limLeave].corpse)) limLeave = -1;
  for (int slot = 0; slot < 3; slot++) {
    LimFx &L = limFx[slot]; int was = L.idx; L.idx = -1;
    for (int i = 0; i < MAX_FISH; i++) { const Fish &f = fishes[i]; if (f.active && !f.dying && !f.corpse && (slot ? isSeasonSpecies(f.species) && (slot == 1 || i != limFx[1].idx) : isHolidaySpecies(f.species)) && (L.idx < 0 || L.idx == limLeave)) L.idx = i; }
    if (L.idx != was) { L.a = 0.0f; L.wait = 10.0f; for (auto &p : L.p) p.on = false; }
    if (L.idx >= 0) updateLimitedOne(L, fishes[L.idx], dt);
  }
}
void updateLimitedOne(LimFx &L, Fish &f, float dt) {
  float life = limLife(f.species), gap = f.species == SP_ICE ? 1.0f : LIM_GAP[f.species - SP_SKELETON];
  for (auto &p : L.p) if (p.on && (p.q += dt) >= life) p.on = false;
  L.next -= dt;
  if (gap > 0.0f && L.next <= 0.0f) { L.next = gap * (f.sleeping ? 2.0f : 1.0f); for (auto &p : L.p) if (!p.on) { p = {true, L.k++, f.x, f.y, 0.0f, f.turnScale >= 0 ? 1.0f : -1.0f}; break; } }
  if (L.a > 0.0f) {
    float was = L.a; L.a += dt / (f.species == SP_KOI ? LIM_KOI_SEC : f.species == SP_SNOW ? LIM_SNOW_SEC : f.species == SP_RABBIT ? LIM_CAKE_SEC : f.species == SP_SKYLAMP ? LIM_LAMP_SEC : f.species == SP_EGGFISH ? LIM_EGG_SEC : f.species == SP_DRAGONBOAT ? LIM_RACE_SEC : f.species == SP_SKELETON ? LIM_BONE_SEC : LIM_ACT_SEC);
    if (f.species == SP_SNOW) snowBallStep(f, L.dir, was, L.a);
    if (f.species == SP_ICE && iceTarget >= 0 && was < 0.38f && L.a >= 0.38f) iceHold[iceTarget] = ICE_HOLD_SEC;   // 寒氣到了，凍住
    if (L.a >= 1.0f) { L.a = 0.0f; L.wait = (f.species == SP_ICE ? 45.0f : 25.0f) + random(0, 35); iceTarget = -1; }
    return;
  }
  L.wait -= dt;
  bool busy = L.idx == gateFish || gateK > 0.0f || dgAct == DA_GATE || (&L != limFx && limFx[&L == limFx + 1 ? 2 : 1].a > 0.0f) || f.sleeping || f.angryTimer > 0.0f || getLifeStage(f) < 2 || L.idx == limLeave || iceHold[L.idx] > 0.0f || (mating.active && (L.idx == mating.maleIdx || L.idx == mating.femaleIdx)) || sharkOn;
  if (L.wait > 0.0f || busy || waitFront(f, dt) || fabsf(f.turnScale) < 0.98f || (f.species == SP_SKELETON && fabsf(f.spine[7] - f.turnScale) > 0.02f)) return;
  float d = f.turnScale > 0 ? 1.0f : -1.0f, ahead = d > 0 ? VIEW_X1 - f.x : f.x - VIEW_X0;
  if (f.species == SP_ICE) { iceTarget = findIceTarget(f, d); if (iceTarget < 0) return; L.dir = d; L.a = 0.001f; return; }      // 前面剛好有魚才放技能
  if (ahead < (f.species == SP_KOI ? 96.0f : 86.0f) || (f.species == SP_DRAGONBOAT && VIEW_W - ahead < 46.0f)) return;            // 前面要有空間
  if ((f.species == SP_KOI || f.species == SP_SKYLAMP || f.species == SP_RABBIT || f.species == SP_SANTA || f.species == SP_NIAN || f.species == SP_SNOW) && f.y < WATER_SURFACE_Y + 62.0f) { f.depthGoal = WATER_SURFACE_Y + 96.0f; return; }   // 要往上跳，先游低一點
  L.dir = d; L.a = 0.001f;
}
LimFx *limOf(int i) { for (auto &L : limFx) if (L.idx == i) return &L; return nullptr; }
// 冰魚前方有沒有可以凍的魚
int findIceTarget(const Fish &f, float d) {
  int best = -1; float bd = 1e9f;
  for (int i = 0; i < MAX_FISH; i++) {
    const Fish &p = fishes[i]; if (&p == &f || !p.active || p.dying || p.corpse || p.sleeping || p.species == SP_DRAGON || i == limLeave || iceHold[i] > 0.0f || p.angryTimer > 0.0f || p.age >= p.maxAge) continue;
    if (mating.active && (i == mating.maleIdx || i == mating.femaleIdx)) continue;
    float dx = (p.x - f.x) * d, dy = fabsf(p.y - f.y); if (dx < 44.0f || dx > 128.0f || dy > 52.0f) continue;
    if (dx + dy < bd) { bd = dx + dy; best = i; }
  }
  return best;
}
// 被凍住的魚停在原地，時間到了冰碎掉就繼續游
bool holdFrozen(Fish &f, int i, float dt, float step) {
  if (iceHold[i] <= 0.0f) return false;
  iceHold[i] -= dt; f.vx = 0.0f; f.y += 0.06f * step; f.baseY = f.depthGoal = f.y; f.noSleep = max(f.noSleep, NOSLEEP_ACTIVE_SEC);
  if (iceHold[i] <= 0.0f) { iceHold[i] = 0.0f; f.effort = 1.0f; f.roamTimer = 0.0f; for (int k = 0; k < 10; k++) spawnSparkleVel(f.x + fastCos(k * 0.628f) * 14, f.y + fastSin(k * 0.628f) * 9, fastCos(k * 0.628f) * 0.9f, fastSin(k * 0.628f) * 0.7f - 0.2f, {190, 240, 255}, 3, 26.0f, (k & 1) == 0); }
  return true;
}
// 動作中慢慢滑行、不轉身；要離開的節日魚一路游出畫面。回傳 true = 這條魚這一幀不用做別的
bool steerLimited(Fish &f, int i, float dt, float step) {
  if (i != limLeave) return false;
  f.sleeping = false; f.targetVx = (f.targetVx >= 0 ? 1.0f : -1.0f) * 1.3f; swimAlongSpine(f, 0.07f, step); f.x += f.vx * step; f.tailPhase += 0.24f * step; f.effort = 0.8f;
  float want = f.targetVx >= 0 ? 1.0f : -1.0f; f.turnScale += constrain(want - f.turnScale, -3.6f * dt, 3.6f * dt);
  if (f.x < VIEW_X0 - 40 || f.x > VIEW_X1 + 40) { f.active = false; limLeave = -1; dirtyNeedSave = true; }
  return true;
}
// 每條魚有自己的前後（0 = 最裡面、1 = 最靠近玻璃），隨機慢慢變；只有兩條沒疊在一起時才換位，不會突然跳到前面
uint8_t fishOrd[MAX_FISH]; float fishZ[MAX_FISH], fishZTo[MAX_FISH], fishZWait[MAX_FISH]; bool fishZOn = false;
static float zRand() { static uint32_t q = 0; if (!q) q = random(1, 2000000000); q ^= q << 13; q ^= q >> 17; q ^= q << 5; return (q >> 8) / 16777216.0f; }
static bool fishTouch(const Fish &a, const Fish &b) {
  if (!a.active || !b.active) return false;
  if (b.species == SP_DRAGON) return fishTouch(b, a);
  const float r = getFishScale(b), w = (b.species == SP_SKELETON ? 50.0f : b.species > SP_DRAGON ? 38.0f : 26.0f) * r, h = (b.species > SP_DRAGON ? 30.0f : 20.0f) * r;
  if (a.species != SP_DRAGON) { const float q = getFishScale(a); return fabsf(a.x - b.x) < w + (a.species == SP_SKELETON ? 50.0f : a.species > SP_DRAGON ? 38.0f : 26.0f) * q && fabsf(a.y - b.y) < h + (a.species > SP_DRAGON ? 30.0f : 20.0f) * q; }
  if ((dgAct != DA_NONE && dgAct != DA_GATE) || a.dying) return true;             // 龍在表演時不換位
  if (gateK > 0.0f && fabsf(b.x - gateCX()) < 52.0f + w && b.y + h > gateBase() - GATE_H - 6.0f) return true;      // 龍門跟著龍排，疊到門也不換位
  const float q = getFishScale(a);
  for (int i = 0; i < DG_N; i += 4) { const float e = (i < 5 || i > 58 ? 26.0f : 14.0f) * q; if (fabsf(dgX[i] - b.x) < w + e && fabsf(dgY[i] - b.y) < h + e) return true; }
  return fabsf(dgPearlX - b.x) < w + 8 && fabsf(dgPearlY - b.y) < h + 8;
}
// 正在做動作、或快要做動作的魚要排多前面；0 = 平常。照樣等沒疊到別的魚才換位，所以不會突然跳到前面
static float fishStage(int i) {
  const Fish &f = fishes[i]; if (!f.active || f.corpse) return 0.0f;
  if (i == gateFish) return 2.4f;
  if ((gateK > 0.0f || dgAct == DA_GATE) && f.species != SP_DRAGON) return 0.0f;      // 龍門的時候，別的魚都先留在後面
  const float bye = goesHome(f) && f.age >= f.maxAge && !f.sleeping ? 1.1f : 0.0f;      // 等著告別的游在前面
  if (f.species == SP_DRAGON) return dgAct != DA_NONE || (dgActWait < 5.0f && !f.sleeping) ? 2.0f : bye;
  const LimFx *L = limOf(i); if (L && (L->a > 0.0f || (L->wait < 4.0f && !f.sleeping))) return 1.6f;
  return mating.active && (i == mating.maleIdx || i == mating.femaleIdx) ? 1.3f : bye;
}
// 前面只剩下也在表演的魚了嗎
bool fishInFront(int i) {
  if (!fishZOn) return false;
  for (int o = MAX_FISH; o-- > 0; ) { if (fishOrd[o] == i) return true; if (fishes[fishOrd[o]].active && fishStage(fishOrd[o]) <= 0.0f) return false; }
  return true;
}
bool gateOver() { if (gateFish < 0 || !fishInFront(gateFish)) return false; bool me = false; for (int o = MAX_FISH; o-- > 0; ) { const int j = fishOrd[o]; if (!fishes[j].active) continue; if (j == gateFish) me = true; else return me && fishes[j].species == SP_DRAGON; } return false; }      // 最前面是要跳的魚，接著是龍，別的魚都在門後面
static void updateFishDepth(float dt) {
  if (!fishZOn) { fishZOn = true; for (int i = 0; i < MAX_FISH; i++) { fishOrd[i] = i; fishZ[i] = fishZTo[i] = zRand(); fishZWait[i] = 4.0f + 10.0f * zRand(); } }
  for (int i = 0; i < MAX_FISH; i++) {
    const float goal = fishStage(i); if (goal > 0.0f) { fishZ[i] += constrain(goal - fishZ[i], -2.5f * dt, 2.5f * dt); continue; }
    if ((fishZWait[i] -= dt) < 0.0f) { fishZWait[i] = 7.0f + 12.0f * zRand(); fishZTo[i] = zRand(); } fishZ[i] += constrain(fishZTo[i] - fishZ[i], -0.25f * dt, 0.25f * dt); }
  for (int i = 0; i + 1 < MAX_FISH; i++) { const uint8_t a = fishOrd[i], b = fishOrd[i + 1]; if (fishZ[a] > fishZ[b] + 0.04f && !fishTouch(fishes[a], fishes[b])) { fishOrd[i] = b; fishOrd[i + 1] = a; } }
}
void drawTankFish(int i, float t) {
  if (i == 0) updateFishDepth(gFrameScale / REF_FPS);
  const Fish *dg = tornadoDragon();
  if (dg) {
    if (i == 0) for (int pass = 0; pass < 3; pass++) for (int o = 0; o < MAX_FISH; o++) { const int j = fishOrd[o], at = &fishes[j] == dg ? 1 : fastSin(dgSwirlA[j]) < 0 ? 0 : 2; if (at == pass) drawTankFishOne(j, t); }
    return;
  }
  if (gateK > 0.0f && fishes[fishOrd[i]].species == SP_DRAGON) drawGate(t);      // 龍門在龍後面、其他魚前面
  if (fishOrd[i] != gagS[0].i && fishOrd[i] != gagS[1].i) drawTankFishOne(fishOrd[i], t);
  if (i == MAX_FISH - 1) for (gagN = 2; gagN-- > 0; ) { if (dgGag >= 0) drawGagFish(dgGag, t); if (!gagN) break; }      // 鑽進裂縫的魚要畫在裂縫前面
  if (i == MAX_FISH - 1) drawGateFront(t);
  if (i == MAX_FISH - 1 && dgAct == DA_GALAXY) drawGalFight(t, true);      // 飛碟和子彈畫在最前面，不被別的魚擋住
  if (i == MAX_FISH - 1) for (auto &f : fishes) if (f.active && f.dying && isLimitedSpecies(f.species)) drawFarewellScene(f, t);      // 告別畫在最前面，不被別的魚擋住
}
// 魚的星空外觀還有多明顯：0 = 沒有、1 = 全滿；剛出來時漸漸亮起，最後慢慢褪掉
float fishSkinK(int i) { const float T = fishSkinT[i]; return T <= 0.0f ? 0.0f : constrain(min((FSKIN_SEC - T) / 0.8f, T / 4.0f), 0.0f, 1.0f); }
void updateFishSkin(float dt) {
  for (int i = 0; i < MAX_FISH; i++) {
    if (fishSkinT[i] <= 0.0f) continue;
    const Fish &f = fishes[i]; if (!f.active || f.species == SP_DRAGON) { fishSkinT[i] = 0.0f; continue; }
    fishSkinT[i] = max(0.0f, fishSkinT[i] - dt); if (f.dying || f.corpse) fishSkinT[i] = min(fishSkinT[i], 3.0f);
    if (fishSkinK(i) > 0.5f && hitT[i] <= 0.0f && !f.sleeping && chance(26)) spawnSparkleVel(f.x - (f.turnScale >= 0 ? 12 : -12), f.y + random(-7, 8), f.turnScale >= 0 ? -0.25f : 0.25f, -0.10f, random(0, 2) ? RGB{190, 130, 255} : RGB{120, 215, 255}, 2, 30.0f, true);
  }
}
void drawTankFishRaw(int i, float t);
// hitA = 被噴到多久了
// 被龍的吐息噴到：不會受傷，只是有反應。hitK = 哪一種龍（0 金、1 白、2 紅、3 藍、4 星空），hitT = 還剩幾秒
float hitT[MAX_FISH], hitA[MAX_FISH]; uint8_t hitK[MAX_FISH]; static uint32_t hitDone = 0;
static const float HIT_SEC[5] = {3.2f, 0.0f, 2.2f, 4.4f, 3.5f};
static const float WARP_IN = 1.2f, WARP_OUT = 2.3f;       // 星空：轉到消失、重新出現的時間
bool hitGone(int i) { return hitT[i] > 0.0f && hitK[i] == 4 && hitA[i] > WARP_IN - 0.15f && hitA[i] < WARP_OUT + 0.1f; }
// 藍龍的電：0 = 沒有在電、1 = 正在電。噴的時候一直電著，之後每隔一下再電一下，越來越短
static float hitZap(int i) {
  static const float AT[5] = {0.0f, 0.95f, 1.85f, 2.80f, 3.80f}, LEN[5] = {0.25f, 0.38f, 0.34f, 0.28f, 0.22f};
  const float e = HIT_SEC[3] - hitT[i]; for (int n = 0; n < 5; n++) if (e >= AT[n] - 0.001f && e < AT[n] + LEN[n]) return 1.0f;
  return 0.0f;
}
void updateBreathHit(float dt) {
  for (int i = 0; i < MAX_FISH; i++) {
    if (hitT[i] <= 0.0f) continue;
    Fish &f = fishes[i]; hitT[i] = f.active && !f.dying && !f.corpse ? max(0.0f, hitT[i] - dt) : 0.0f; const float a0 = hitA[i]; hitA[i] += dt;
    if (hitK[i] == 4 && hitT[i] > 0.0f && a0 < WARP_OUT - 0.1f && hitA[i] >= WARP_OUT - 0.1f) {      // 換到離得夠遠的地方
      float bx = f.x, by = f.y, bd = -1.0f; for (int n = 0; n < 14; n++) { const float x = VIEW_X0 + 34.0f + random(0, VIEW_W - 68), y = WATER_SURFACE_Y + 34.0f + random(0, max(1, (int)(VIEW_Y1 - 62 - WATER_SURFACE_Y - 34))); const float d = fabsf(x - f.x) + fabsf(y - f.y); if (d > bd) { bd = d; bx = x; by = y; } if (n > 3 && bd > 85.0f) break; }
      f.x = bx; f.y = f.baseY = f.depthGoal = by; f.vx = 0.0f; f.pitch = 0.0f; f.targetVx = (bx < (VIEW_X0 + VIEW_X1) * 0.5f ? 1.0f : -1.0f) * 0.8f; const float d = f.targetVx > 0.0f ? 1.0f : -1.0f; f.turnScale = d; for (float &z : f.spine) z = d;
    }
    if ((hitK[i] == 2 || hitK[i] == 3) && hitT[i] > 0.0f && hitA[i] < 2.6f && dgAct == DA_BREATH && breathClock() < BREATH_STOP + 0.15f) hitT[i] = HIT_SEC[hitK[i]];      // 還在噴：停著被燒、被電
    if (hitK[i] == 2 && hitT[i] > 1.9f && chance(14)) spawnSparkleVel(f.x + random(-9, 10), f.y - 6, 0.0f, -0.5f, {255, 130, 40}, 2, 20.0f, false);      // 火星
    if (hitK[i] == 0 && hitT[i] > 0.4f && chance(9)) spawnSparkleVel(f.x + random(-14, 15), f.y + random(-9, 10), 0.0f, -0.12f, {255, 226, 120}, 2, 22.0f, true);
  }
  if (dgAct != DA_BREATH || dgActT < 0.8f) { hitDone = 0; return; }
  const float T = breathClock(); if (T < 0.15f || T > BREATH_STOP + 0.25f) return;
  const Fish *dg = nullptr; for (const Fish &f : fishes) if (f.active && f.species == SP_DRAGON && !f.dying && !f.corpse) dg = &f;
  if (!dg) return;
  const float ds = getFishScale(*dg), reach = 88.0f * ds * min(1.0f, (T - 0.05f) / 0.45f), ca = fastCos(dgFaceA), sa = fastSin(dgFaceA);
  for (int i = 0; i < MAX_FISH; i++) {
    Fish &f = fishes[i];
    if ((hitDone >> i & 1) || !f.active || f.dying || f.corpse || f.sleeping || f.species == SP_DRAGON || iceHold[i] > 0.0f || i == limLeave || i == gateFish || i == gagS[0].i || i == gagS[1].i || f.age >= f.maxAge) continue;
    if (mating.active && (i == mating.maleIdx || i == mating.femaleIdx)) continue;
    const float dx = f.x - dgMouthX, dy = f.y - dgMouthY, along = dx * ca + dy * sa, side = fabsf(dy * ca - dx * sa);
    if (along < 2.0f || along > reach + 8.0f || side > 11.0f + along * 0.16f) continue;
    hitDone |= 1UL << i; const int k = dgVar(dg->variant); f.effort = 1.0f; f.noSleep = max(f.noSleep, NOSLEEP_ACTIVE_SEC);
    if (k == 1) { iceHold[i] = ICE_HOLD_SEC; continue; }
    hitK[i] = k; hitT[i] = HIT_SEC[k]; hitA[i] = 0.0f;
    if (k == 0) { f.targetVx = (ca >= 0.0f ? 1.0f : -1.0f) ; if ((ca >= 0.0f && f.x > VIEW_X1 - 40) || (ca < 0.0f && f.x < VIEW_X0 + 40)) f.targetVx = -f.targetVx; f.climb = 1.1f; f.depthGoal = constrain(f.baseY + (dy >= 0.0f ? 34.0f : -34.0f), WATER_SURFACE_Y + 26.0f, (float)(VIEW_Y1 - 40)); f.roamTimer = 1.8f; }
  }
}
// 被火燒、被電到、被轉暈的時候停在原地。回傳 true = 這一幀不用做別的
bool holdHit(Fish &f, int i, float dt, float step) {
  if (hitT[i] <= 0.0f || hitK[i] == 0) return false;
  if (hitK[i] == 3) {                                     // 電著的時候整條僵住，沒電的時候照常游
    if (hitZap(i) <= 0.0f) return false;
    f.vx = 0.0f; f.baseY = f.depthGoal = f.y; f.effort = 1.0f; f.noSleep = max(f.noSleep, NOSLEEP_ACTIVE_SEC); return true;
  }
  f.vx *= max(0.0f, 1.0f - (hitK[i] == 2 ? 0.30f : 0.12f) * step); f.x = constrain(f.x + f.vx * step, (float)(VIEW_X0 + 14), (float)(VIEW_X1 - 14)); f.baseY = f.depthGoal = f.y; f.tailPhase += (hitK[i] == 2 ? (hitT[i] < 1.8f && hitT[i] > 0.5f ? 0.9f : 0.03f) : 0.2f) * step;
  if (hitK[i] == 2) { const float d = f.turnScale >= 0.0f ? 1.0f : -1.0f, q = min(1.0f, 0.12f * step); f.turnScale += (d - f.turnScale) * q; for (float &z : f.spine) z += (d - z) * q; f.pitch -= f.pitch * q; } f.noSleep = max(f.noSleep, NOSLEEP_ACTIVE_SEC);
  return true;
}
void drawTankFishOne(int i, float t);
// 星空：像陀螺一樣越轉越快、越縮越小，最後一閃不見；出現的時候倒過來
static void drawWarpFish(int i, float t) {
  Fish &f = fishes[i]; const Fish was = f; const float left = hitT[i], age = hitA[i]; const bool out = age >= WARP_OUT - 0.1f; const float u = constrain(out ? (HIT_SEC[4] - age) / (HIT_SEC[4] - WARP_OUT) : age / WARP_IN, 0.0f, 1.0f), s = getFishScale(f);
  const float z = 1.0f - dgEase((u - 0.15f) / 0.85f), c = fastCos(6.2831853f * 3.0f * u * u) * (was.turnScale >= 0.0f ? 1.0f : -1.0f);
  static const RGB H[3] = {{255, 130, 215}, {130, 215, 255}, {190, 130, 255}};
  if (!hitGone(i) || (out && z > 0.0f)) for (int pass = 0; pass < 2; pass++) {
    if (pass && z > 0.07f) { hitT[i] = 0.0f; f.turnScale = c; for (float &q : f.spine) q = c; f.pitch = 0.0f; farewellZoom = z; drawTankFishOne(i, t); farewellZoom = 1.0f; f = was; hitT[i] = left; }
    for (int n = 0; n < 16; n++) {                        // 一圈圈星星跟著轉進中間；後半圈在魚後面
      const float a = n * 0.3927f * 5.0f + u * 13.0f, r = (8.0f + (n % 4) * 6.0f) * s * (1.0f - 0.9f * u * u), dep = fastSin(a), m = min(1.0f, u * 4.0f) * (0.65f + 0.35f * dep); if ((dep >= 0.0f) != (pass == 1)) continue;
      const int x = (int)(f.x + fastCos(a) * r), y = (int)(f.y + dep * r * 0.42f + ((n * 7 % 9) - 4) * 2.2f * (1.0f - u)), g = n % 3 ? 1 : 2; const RGB &q = H[n % 3]; const uint16_t w = canvas.color565((uint8_t)(q.r * m), (uint8_t)(q.g * m), (uint8_t)(q.b * m)); cvHLine(x - g, y, g * 2 + 1, w); cvVLine(x, y - g, g * 2 + 1, w);
    }
  }
  const float fl = 1.0f - fabsf(age - (out || age > 1.7f ? WARP_OUT : WARP_IN)) / 0.16f;      // 不見、出現的那一下閃一下
  if (fl > 0.0f) { const int g = (int)(13.0f * fl); glowDisc((int)f.x, (int)f.y, (int)(12.0f * fl), {190, 120, 255}, 0.9f * fl); cvHLine((int)f.x - g, (int)f.y, g * 2 + 1, TFT_WHITE); cvVLine((int)f.x, (int)f.y - g, g * 2 + 1, TFT_WHITE); cvFillCircle((int)f.x, (int)f.y, (int)(2.5f * fl), TFT_WHITE); }
}
static void drawHitFish(int i, float t) {
  if (hitK[i] == 4) { drawWarpFish(i, t); return; }
  Fish &f = fishes[i]; const Fish was = f; const int kind = hitK[i]; const float left = hitT[i], age = hitA[i], zap = kind == 3 ? hitZap(i) : 0.0f, k = constrain(kind == 2 ? age / 0.8f : kind == 3 ? min(zap, age / 0.08f) : min(age / 0.25f, left / 0.7f), 0.0f, 1.0f), s = getFishScale(f);
  hitT[i] = 0.0f;                                         // 先照原本的樣子畫，再改顏色
  const float shake = kind == 2 ? constrain((1.8f - left) / 1.3f, 0.0f, 1.0f) : 0.0f;      // 紅：火停了以後，抖灰抖到哪裡
  if (shake > 0.0f && shake < 1.0f) { const float g = fastSin(shake * 3.1416f), a = shake * 34.0f, d = f.turnScale; f.x += 3.2f * g * fastSin(a); f.pitch = 0.16f * g * fastSin(a + 1.2f); for (int n = 0; n < 8; n++) f.spine[n] = d * (1.0f - 0.55f * g * (0.5f + 0.5f * fastSin(a - n * 0.7f))); }      // 左右甩
  const int hw = 62, hh = 44, x0 = max(VIEW_X0, (int)f.x - hw), y0 = max(VIEW_Y0, (int)f.y - hh), w = min(VIEW_X1, (int)f.x + hw) - x0 + 1, h = min(VIEW_Y1, (int)f.y + hh) - y0 + 1;
  RowKeep keep; if (kind != 0 && k > 0.0f && w > 2 && h > 2 && keep.make(w, h)) for (int r = 0; r < h; r++) memcpy(keep(r), canvasBuf + (y0 + r) * SCREEN_W + x0, w * 2);
  gildAmt = kind == 0 ? (int)(k * 32.0f) : 0; gildX = (int)(f.x - 40 + fmodf(age * 70.0f, 110.0f)) + ((int)f.y - 44) / 2; drawTankFishOne(i, t); gildAmt = 0; gildX = -999;
  if (keep) {
    const bool flash = kind == 3 && ((int)(t * 14.0f) & 1); const int gx = (int)(f.x - 40 + fmodf(age * 70.0f, 110.0f));
    for (int r = 0; r < h; r++) {
      uint16_t *p = canvasBuf + (y0 + r) * SCREEN_W + x0; const uint16_t *q = keep(r);
      for (int c = 0; c < w; c++) {
        if (p[c] == q[c]) continue;
        const uint16_t o = swap565(p[c]); const int L = (((o >> 11) * 2 * 77 + ((o >> 5) & 63) * 150 + (o & 31) * 2 * 29) >> 8); uint16_t z = o;      // L = 亮度 0~63
        if (kind == 0) { const int sh = abs(x0 + c + (r >> 1) - gx) < 5 ? 20 : 0; z = canvas.color565(min(255, 60 + L * 4 + sh * 3), min(255, 28 + L * 3 + (L > 44 ? (L - 44) * 4 : 0) + sh * 4), min(255, L > 36 ? (L - 36) * 6 + sh * 3 : 4 + sh * 3)); }      // 鍍金，一道亮光掃過去
        else if (kind == 2) { const int ux = (x0 + c - (int)f.x + 128) >> 1, uy = (y0 + r - (int)f.y + 128) >> 1; const uint32_t hs = ((uint32_t)(ux * 73856093) ^ (uint32_t)(uy * 19349663)) * 2654435761u; if (L < 52 && (hs >> 24) >= (uint32_t)(shake * 256.0f)) { const int g = 14 + L; z = canvas.color565(g + 8, g, g); } }      // 燻黑，眼睛還是亮的；抖灰的時候一塊一塊掉
        else z = flash ? canvas.color565(min(255, 40 + (63 - L) * 4), min(255, 110 + (63 - L) * 3), 255) : mix565(o, canvas.color565(150, 225, 255), 7);      // 電到：黑白反過來閃
        p[c] = swap565(mix565(o, z, (int)(k * 32.0f)));
      }
    }
  }
  if (kind == 3 && k > 0.2f) for (int n = 0; n < 3; n++) {      // 身上竄來竄去的電
    const int beat = (int)(t * 16.0f) + n * 5; float a = (beat * 37 % 63) * 0.1f, px = f.x + fastCos(a) * 11 * s, py = f.y + fastSin(a) * 7 * s;
    for (int j = 1; j <= 3; j++) { const float b = a + ((beat * 7 + j * 13) % 11 - 5) * 0.16f, d = 1.0f + j * 0.38f, x = f.x + fastCos(b) * 13 * s * d, y = f.y + fastSin(b) * 9 * s * d; cvLine((int)px, (int)py, (int)x, (int)y, j < 3 ? TFT_WHITE : canvas.color565(90, 190, 255)); px = x; py = y; }
  }
  if (shake > 0.0f) for (int n = 0; n < 40; n++) {        // 抖下來的灰：往兩邊飛開，慢慢往下沉、散掉
    const float born = n * 1.0f / 40.0f, u = (1.8f - left - born) / 0.8f; if (u <= 0.0f || u >= 1.0f) continue;
    const float d = n & 1 ? 1.0f : -1.0f, v = 13.0f + n * 29 % 21; const int x = (int)(f.x + d * (9.0f + v * (1.7f - 0.7f * u) * u) * s), y = (int)(f.y + ((n * 13 % 21 - 13) - 7.0f * u + 19.0f * u * u) * s), g = (int)((n % 3 ? 172 : 112) * (1.0f - u * u)), z = n % 3 ? 2 : 3; if (g > 12) cvFillRect(x, y, u > 0.75f ? 1 : z, u > 0.75f ? 1 : z, canvas.color565(g, g, g));
  }
  if (kind == 2 && shake < 0.5f) for (int n = 0; n < 5; n++) {            // 頭上冒出一團團的煙，越飄越大越淡
    const float u = fmodf(age * 0.75f + n * 0.2f, 1.0f); if (age < u / 0.75f) continue; const float m = (1.0f - u) * min(1.0f, u * 6.0f) * k * (1.0f - shake * 2.0f); const uint8_t g = (uint8_t)(150 * m); if (g < 14) continue;
    cvFillCircle((int)(f.x + (n * 7 % 5 - 2) * 4 * s + fastSin(u * 7.0f + n) * 3), (int)(f.y - (9 + 24 * u) * s), 1 + (int)(3.4f * u), canvas.color565(g, g, (uint8_t)(g + g / 8)));
  }
  hitT[i] = left; f = was;
}
// 照原本的樣子畫好，再把畫到的點換成星空色：亮的還是亮、暗的還是暗，所以形狀和花紋都看得出來
void drawTankFishOne(int i, float t) {
  if (hitT[i] > 0.0f && fishes[i].active) { drawHitFish(i, t); return; }
  const int k = fishes[i].active ? (int)(fishSkinK(i) * 16.0f + 0.5f) : 0; if (!k) { drawTankFishRaw(i, t); return; }
  static uint16_t lut[16][32], rim[16]; static bool ready = false;
  if (!ready) {                                           // 16 種顏色（深藍紫 → 藍 → 洋紅來回）× 32 種亮度
    ready = true;
    for (int h = 0; h < 16; h++) {
      const float a = 0.5f + 0.5f * fastSin(h * 0.3927f), b = 0.5f + 0.5f * fastSin(h * 0.3927f + 2.4f);
      const float P[5][3] = {{6, 4, 26}, {30 + 26 * a, 18, 86 + 20 * b}, {66 + 90 * a, 50 + 40 * b, 190}, {150 + 90 * a, 130 + 70 * b, 250}, {250, 244, 255}};
      for (int l = 0; l < 32; l++) { const float q = l * 3.99f / 31.0f; const int g = (int)q; const float m = q - g; lut[h][l] = canvas.color565((uint8_t)(P[g][0] + (P[g + 1][0] - P[g][0]) * m), (uint8_t)(P[g][1] + (P[g + 1][1] - P[g][1]) * m), (uint8_t)(P[g][2] + (P[g + 1][2] - P[g][2]) * m)); }
      rim[h] = canvas.color565((uint8_t)(110 + 145 * a), (uint8_t)(110 + 100 * b), 255);
    }
  }
  const Fish &f = fishes[i]; const int hw = 62, hh = 44, x0 = max(VIEW_X0, (int)f.x - hw), y0 = max(VIEW_Y0, (int)f.y - hh), w = min(VIEW_X1, (int)f.x + hw) - x0 + 1, h = min(VIEW_Y1, (int)f.y + hh) - y0 + 1;
  RowKeep keep; if (w <= 2 || h <= 2 || !keep.make(w, h)) { drawTankFishRaw(i, t); return; }
  for (int r = 0; r < h; r++) memcpy(keep(r), canvasBuf + (y0 + r) * SCREEN_W + x0, w * 2);
  drawTankFishRaw(i, t);
  const int S = f.turnScale >= 0 ? 1 : -1, fx = (int)f.x, fy = (int)f.y, flow = (int)(t * 9.0f);
  auto mix = [&](uint16_t a, uint16_t b, int m) { const uint32_t A = (a | ((uint32_t)a << 16)) & 0x07E0F81FUL, B = (b | ((uint32_t)b << 16)) & 0x07E0F81FUL, C = ((A * (32 - m) + B * m) >> 5) & 0x07E0F81FUL; return (uint16_t)(C | (C >> 16)); };
  // 先記下哪些點是魚，換色時才不會認錯邊緣
  auto hit = [&](int c, int r) { return canvasBuf[(y0 + r) * SCREEN_W + x0 + c] != keep(r)[c]; };
  static uint8_t up[128], now[128];
  memset(up, 0, sizeof(up)); bool seen = false;
  for (int r = 0; r < h; r++) {
    uint16_t *p = canvasBuf + (y0 + r) * SCREEN_W + x0; const uint16_t *q = keep(r);
    int ca = 0, cb = w; while (ca < cb && p[ca] == q[ca]) ca++; while (cb > ca && p[cb - 1] == q[cb - 1]) cb--;
    memset(now, 0, w); if (ca >= cb) { if (seen) memset(up, 0, w); seen = false; continue; }      // 這一列沒有魚
    seen = true; const uint16_t *p2 = p + SCREEN_W, *q2 = r + 1 < h ? keep(r + 1) : q; const int hb = ((y0 + r - fy) >> 1) - flow;
    for (int c = ca; c < cb; c++) now[c] = p[c] != q[c];
    for (int c = ca; c < cb; c++) {
      if (!now[c]) continue;
      const uint16_t o = swap565(p[c]); const int L = (((o >> 11) * 2 * 77 + ((o >> 5) & 63) * 150 + (o & 31) * 2 * 29) >> 8);      // 0~63
      const int H = (((x0 + c - fx) * S + hb) >> 2) & 15; const bool edge = !up[c] || !c || !now[c - 1] || c == w - 1 || !now[c + 1] || r == h - 1 || p2[c] == q2[c];
      uint16_t z = mix(lut[H][min(31, L * L / 118)], o, 5); if (edge) z = mix(z, rim[H], 17);
      p[c] = swap565(k >= 16 ? z : mix(o, z, k * 2));
    }
    memcpy(up, now, w);
  }
  static const int8_t ST[13][2] = {{-12, 1}, {2, 5}, {7, -5}, {-4, -4}, {-15, -3}, {-9, 5}, {-6, -7}, {-1, 1}, {3, -10}, {5, 7}, {9, -2}, {-20, 6}, {12, 5}};      // 身上一閃一閃的星星
  const float s = getFishScale(f);
  for (int n = 0; n < 13; n++) {
    const float m = fastSin(t * (1.6f + n * 0.23f) + n * 2.1f) * k / 16.0f; if (m < 0.05f) continue;
    const int c = fx + (int)(ST[n][0] * s * S * fabsf(f.turnScale)) - x0, r = fy + (int)(ST[n][1] * s) - y0; if (c < 2 || r < 2 || c >= w - 2 || r >= h - 2 || !hit(c, r)) continue;
    const uint16_t W = canvas.color565(255, 255, 255), V = canvas.color565(200, 190, 255); cvPixel(x0 + c, y0 + r, W); if (m > 0.55f) { cvPixel(x0 + c - 1, y0 + r, V); cvPixel(x0 + c + 1, y0 + r, V); cvPixel(x0 + c, y0 + r - 1, V); cvPixel(x0 + c, y0 + r + 1, V); }
  }
  
}
void drawTankFishRaw(int i, float t) {
  if (!fishes[i].active) return;
  if (fishes[i].corpse && fishes[i].species == SP_ICE && sinkT[i] < 0.0f) { Fish g = fishes[i]; g.corpse = false; g.sleeping = true; g.y -= 7; drawUnifiedPixelFish(g, t); drawIceBlock(g, 2.0f); return; }      // 冰魚結成一塊冰
  if (fishes[i].corpse) {                                 // 先慢慢褪色、翻肚，再沉下去
    Fish g = fishes[i]; const float q = min(1.0f, max(0.0f, sinkT[i]) / 1.2f), c = fastCos(q * 3.1415927f);
    deadK = q; if (g.species != SP_DRAGON) { rollK = 0.42f + 0.58f * fabsf(c); g.corpse = c <= 0.0f; }
    drawUnifiedPixelFish(g, t); deadK = 0.0f; rollK = 1.0f; return;
  }
  if (fishes[i].dying && isLimitedSpecies(fishes[i].species)) return;
  limNow = limOf(i); Fish g = fishes[i]; bool iced = iceHold[i] > 0.0f;
  if (limNow && limNow->a > 0.0f && !iced) poseLimited(g);
  yawnK = iced ? 0.0f : yawnOpen(i); napK = iced ? 0.0f : nodT[i]; lazyK = iced ? 0.0f : restK[i]; byeK = byeGlow(i, t);
  drawIdx = i; drawRareAura(g, t, false); drawUnifiedPixelFish(g, t); drawIdx = -1;
  yawnK = byeK = napK = lazyK = 0.0f; if (!iced) drawRareAura(g, t, true); else drawIceBlock(g, iceHold[i]);
  limNow = nullptr; limSplit = limLid = limStill = 0.0f;
}

// ================= 水母的動作：衝刺噴泡泡、收起來慢慢沉、發光圈 =================
enum { JA_NONE, JA_DASH, JA_SINK, JA_GLOW };
uint8_t   jellyAct = JA_NONE;
float     jellyT = 0.0f, jellyWait = 18.0f;
bool updateJellyAct(float dt, float step) {
  TankJelly &j = tankJelly;
  if (jellyAct == JA_NONE) {
    jellyWait -= dt; if (jellyWait > 0.0f) return false;
    int a, b; if (sharkOn || getNewYearShowState(a, b) != 0) { jellyWait = 5.0f; return false; }
    bool low = j.y > WATER_SURFACE_Y + 82.0f; int r = random(0, 10);
    jellyAct = r < 6 ? (low ? JA_DASH : JA_SINK) : JA_GLOW; jellyT = 0.0f;
  }
  jellyT += dt; const float T = jellyT; float rate = 2.4f, soft = min(1.0f, 0.08f * step); bool done = false;
  switch (jellyAct) {
    case JA_DASH: {                                               // 用力收縮三下往上衝，後面噴泡泡
      rate = 7.5f; float sq = max(0.0f, fastSin(j.pulsePhase + 0.5f)); j.vy += ((T < 2.4f ? -0.5f - 1.7f * sq : 0.1f) - j.vy) * min(1.0f, 0.2f * step); j.drift += (j.vx * 1.5f - j.drift) * soft;
      if (T < 2.4f && chance(5)) spawnBubbleAt(j.x + random(-4, 5), j.y + 24, false);
      done = T > 2.8f || j.y < WATER_SURFACE_Y + 30.0f; } break;
    case JA_SINK: rate = 0.7f; j.vy += (0.55f - j.vy) * soft; j.drift += (fastSin(T * 1.9f) * 0.55f - j.drift) * soft; done = T > 4.5f || j.y > VIEW_Y1 - 74.0f; break;     // 像降落傘左右飄
    case JA_GLOW: j.vy += (0.0f - j.vy) * soft; j.drift += (0.0f - j.drift) * soft; done = T > 3.2f; break;
  }
  j.pulsePhase += dt * rate; if (j.pulsePhase > 6.2831853f) j.pulsePhase -= 6.2831853f;
  j.x += j.drift * step; j.y += j.vy * step;
  j.x = constrain(j.x, VIEW_X0 + 22.0f, VIEW_X1 - 22.0f); j.y = constrain(j.y, WATER_SURFACE_Y + 26.0f, VIEW_Y1 - 68.0f);
  if (done) { jellyAct = JA_NONE; jellyWait = 20.0f + random(0, 25); }
  return true;
}
void drawJellyExtras(float t) {
  if (jellyAct != JA_GLOW) return;
  for (int k = 0; k < 3; k++) {                                   // 一圈圈光點散開
    float q = jellyT - k * 0.55f; if (q <= 0 || q >= 1.5f) continue;
    float r = 10 + q * 30, m = 1 - q / 1.5f; int n = 14 + k * 2, w = m > 0.5f ? 2 : 1; uint16_t c = limCol(150, 235, 255, m);
    for (int i = 0; i < n; i++) { float a = i * 6.2831853f / n + k * 0.3f + q * 0.5f; cvFillRect((int)(tankJelly.x + fastCos(a) * r), (int)(tankJelly.y + fastSin(a) * r * 0.8f), w, w, c); }
  }
}
void resetGuests() { crabSnowT = 0.0f; for (auto &q : gateHorn) q = 0.0f; swapEgg = -1; dgVoidT = 0.0f; for (auto &q : fishSkinT) q = 0.0f; for (auto &q : hitT) q = 0.0f; farewellGo = 0; iceTarget = -1; for (int i = 0; i < MAX_FISH; i++) iceHold[i] = 0.0f; sharkOn = false; resetSharkWait(); jellyAct = JA_NONE; jellyWait = 18.0f; crabSolo = -1; holidayWait = HOLIDAY_EGG_WAIT; limLeave = -1; for (auto &L : limFx) { L.idx = -1; L.a = 0.0f; L.wait = 14.0f; for (auto &p : L.p) p.on = false; } }

void tryStartMating() {
  if (mating.active || sharkOn || dgAct == DA_GATE) return;
  if (countNormalFish() >= MAX_POP) return;
  int maleIdx = -1, femaleIdx = -1;
  for (int i = 0; i < MAX_FISH; i++) {
    Fish &f = fishes[i];
    if (!f.active || f.dying || f.corpse || f.sleeping || f.species == SP_DRAGON) continue;   // 神龍不生育
    if (i == limLeave || iceHold[i] > 0.0f || hitT[i] > 0.0f || getLifeStage(f) != 3 || f.mateCooldown > 0.0f || f.angryTimer > 0.0f || f.fullness < HUNGRY_THRESHOLD) continue;
    if (!f.isFemale && maleIdx < 0) maleIdx = i;
    if (f.isFemale  && femaleIdx < 0) femaleIdx = i;
  }
  if (maleIdx >= 0 && femaleIdx >= 0) {
    mating.active = true; mating.maleIdx = maleIdx; mating.femaleIdx = femaleIdx;
    mating.phase = 0; mating.timer = 0.0f;
    mating.angle = 1.0f;
    mating.cx = constrain((fishes[maleIdx].x + fishes[femaleIdx].x) * 0.5f, (float)(VIEW_X0 + 62), (float)(VIEW_X1 - 62));
    mating.cy = constrain((fishes[maleIdx].y + fishes[femaleIdx].y) * 0.5f, WATER_SURFACE_Y + 38.0f, (float)(VIEW_Y1 - 74));
  }
}

// 朝目標游過去：先轉身再往前，快到了慢下來。回傳還有多遠
float swimToward(Fish &f, float tx, float ty, float speed, float step) {
  float dx = tx - f.x, dy = ty - f.y, dist = sqrtf(dx * dx + dy * dy) + 0.001f;
  float spd = speed * constrain(dist / 24.0f, 0.35f, 1.0f);
  if (fabsf(dx) < 8.0f) f.vx += (constrain(dx * 0.08f, -0.6f, 0.6f) - f.vx) * min(1.0f, 0.14f * step);
  else { f.targetVx = dx / dist * spd; swimAlongSpine(f, 0.14f, step); }
  f.vy += (dy / dist * min(spd, dist * 0.10f) - f.vy) * min(1.0f, 0.16f * step);
  f.x = constrain(f.x + f.vx * step, (float)(VIEW_X0 + 12), (float)(VIEW_X1 - 12));
  f.y = max(WATER_SURFACE_Y + 18.0f, f.y + f.vy * step);
  f.effort    += (0.8f - f.effort) * min(1.0f, 0.10f * step);
  f.tailPhase += 0.32f * step;
  return dist;
}
// 在定點附近輕輕游動，臉朝 face 那一邊
void hoverAt(Fish &f, float tx, float ty, float face, float step) {
  f.targetVx = face * 0.4f;
  f.vx += (constrain((tx - f.x) * 0.09f, -0.7f, 0.7f) - f.vx) * min(1.0f, 0.16f * step);
  f.vy += (constrain((ty - f.y) * 0.09f, -0.7f, 0.7f) - f.vy) * min(1.0f, 0.16f * step);
  f.x += f.vx * step; f.y += f.vy * step;
  f.effort    += (0.35f - f.effort) * min(1.0f, 0.08f * step);
  f.tailPhase += 0.17f * step;
}

// 求偶：游到一起 → 並排一起游，上下交錯換位置 → 一起到水底下蛋
void updateMating(float dt, float step) {
  if (!mating.active) return;
  Fish &m = fishes[mating.maleIdx];
  Fish &f = fishes[mating.femaleIdx];
  if (!m.active || !f.active || m.dying || f.dying || m.corpse || f.corpse) { mating.active = false; return; }
  m.sleeping = false; f.sleeping = false;
  m.noSleep = max(m.noSleep, NOSLEEP_MATED_SEC); f.noSleep = max(f.noSleep, NOSLEEP_MATED_SEC);
  mating.timer += dt;

  float side = mating.angle;                              // 共舞時是往哪邊游，下蛋時是公魚在母魚的左邊（-1）或右邊（+1）
  if (mating.phase == 0) {                                // 各自游過來會合，公魚在上、母魚在下
    float dm = fabsf(mating.cx - m.x), df = fabsf(mating.cx - f.x);
    swimToward(m, mating.cx, mating.cy - 20.0f, 1.40f, step);
    swimToward(f, mating.cx, mating.cy + 20.0f, 1.40f, step);
    if ((dm < 22.0f && df < 22.0f && fabsf(m.y - f.y) > 14.0f) || mating.timer > 6.0f) {
      mating.phase = 1; mating.timer = 0.0f;
      mating.angle = (f.turnScale >= 0.0f) ? 1.0f : -1.0f;                                        // 順著母魚的方向一起游
      spawnHeart(mating.cx, mating.cy - 30.0f);
    }
  } else if (mating.phase == 1) {                         // 共舞：同一個方向並排游，一上一下慢慢交換，到邊邊一起轉身
    float mid = (m.x + f.x) * 0.5f;
    if (mid > VIEW_X1 - 74.0f)      mating.angle = -1.0f;
    else if (mid < VIEW_X0 + 74.0f) mating.angle = 1.0f;
    float weave = fastCos(mating.timer * 0.95f) * 20.0f, lead = fastSin(mating.timer * 0.95f) * 34.0f, wave = fastSin(mating.timer * 2.1f) * 5.0f;   // 交換上下時一前一後，不會疊在一起
    for (int k = 0; k < 2; k++) {
      Fish &a = k ? f : m, &b = k ? m : f;
      float ty = mating.cy + wave + (k ? weave : -weave);
      a.targetVx = mating.angle * 1.15f + constrain((b.x + (k ? lead : -lead) - a.x) * 0.035f, -0.55f, 0.55f);   // 落後的加快一點，保持隊形
      swimAlongSpine(a, 0.10f, step);
      a.x = constrain(a.x + a.vx * step, (float)(VIEW_X0 + 12), (float)(VIEW_X1 - 12));
      a.vy += (constrain((ty - a.y) * 0.07f, -0.8f, 0.8f) - a.vy) * min(1.0f, 0.16f * step);
      a.y += a.vy * step;
      a.effort    += (0.85f - a.effort) * min(1.0f, 0.08f * step);
      a.tailPhase += 0.30f * step;
    }
    if (chance(20)) spawnHeart(mid + random(-10, 11), mating.cy - 26);
    if (mating.timer >= 7.0f) {
      mating.phase = 2; mating.timer = 0.0f;
      mating.cx = constrain(f.x + mating.angle * 34.0f, (float)(VIEW_X0 + 62), (float)(VIEW_X1 - 62));
      mating.angle = (m.x < f.x) ? -1.0f : 1.0f;
    }
  } else if (mating.phase == 2) {                         // 一起斜斜游到水底，母魚下蛋、公魚在旁邊陪著
    float ty = (float)(VIEW_Y1 - 38), fDist = sqrtf((mating.cx - f.x) * (mating.cx - f.x) + (ty - f.y) * (ty - f.y));
    if (fDist > 6.0f) swimToward(f, mating.cx, ty, 1.35f, step);
    else              hoverAt(f, mating.cx, ty, (f.targetVx >= 0.0f) ? 1.0f : -1.0f, step);
    float mx = mating.cx + side * 38.0f, my = ty - 22.0f;
    if (fabsf(mx - m.x) + fabsf(my - m.y) > 12.0f) swimToward(m, mx, my, 1.25f, step);
    else                                           hoverAt(m, mx, my, -side, step);

    if (fDist <= 7.0f || mating.timer >= 5.0f) {
      layMatingEggs(m, f);
      spawnHeart(f.x, f.y - 16);
      m.mateCooldown = MATE_COOLDOWN_SEC; f.mateCooldown = MATE_COOLDOWN_SEC;
      f.fullness = max(15.0f, f.fullness - 20.0f);
      mating.active = false;
      saveProgress();
    }
  }
  // 從現在的位置接著游，不會滑回原來的深度
  m.baseY = constrain(m.y, WATER_SURFACE_Y + 24.0f, (float)(VIEW_Y1 - 38)); f.baseY = constrain(f.y, WATER_SURFACE_Y + 24.0f, (float)(VIEW_Y1 - 38));
  m.depthGoal = VIEW_Y0 + VIEW_H * 0.42f; f.depthGoal = VIEW_Y0 + VIEW_H * 0.58f;
}

// ================= 更新水草、小螃蟹、魚缸水母 =================
// ================= 死魚沉底與螃蟹搬運（全程連續移動，不瞬移） =================
const float CORPSE_FLOOR_Y  = VIEW_Y1 - 14.0f;
const float CORPSE_REST_SEC = 1.5f;    // 躺在缸底不動多久後，螃蟹才會過來
const float HAUL_FISH_GAP   = 22.0f, HAUL_CRAB_GAP = 20.0f; // 拖行時螃蟹與屍體的距離

bool  floorThud    = false;   // 剛剛有死魚碰到缸底
float crabSleepIn  = -1.0f;   // 還有幾秒該回窩睡覺（-1 = 還沒排）

// 可以倒下了：沒在做動作、沒在轉身，才不會突然變樣子
bool canSink(const Fish &f, int i) {
  if (f.species == SP_DRAGON) return dgAct == DA_NONE && crabRide == 0 && dragonFarewellDelay < 0.0f;
  const LimFx *L = limOf(i);
  return fabsf(f.turnScale) > 0.98f && fabsf(f.spine[7] - f.turnScale) < 0.05f && iceHold[i] <= 0.0f && hitT[i] <= 0.0f && i != limLeave && i != gateFish && i != gagS[0].i && i != gagS[1].i && !(L && L->a > 0.0f) && !(farewellGo >> i & 1) && !tornadoDragon();
}
void startSink(Fish &f, float t) {
  f.dying = false; f.corpse = true; f.sleepTimer = CORPSE_REST_SEC; sinkT[&f - fishes] = 0.0f; dirtyNeedSave = true;
  if (f.species == SP_DRAGON) { for (int k = 0; k < 12; k++) { const float a = k * 0.5235988f; spawnSparkleVel(dgPearlX, dgPearlY, fastCos(a) * 0.8f, fastSin(a) * 0.8f + 0.3f, DRAGON_PAL[dgVar(f.variant)][3], 2, 30.0f, false); } }
  else if (isRareSpecies(f.species)) spawnRareDeathBurst(f.x, f.y, f.species, t);
  else spawnBubbleAt(f.x, f.y, true);
}
// 龍整條軟下來：每一節沉得快慢不同，碰到缸底就躺平
static void sinkDragon(Fish &f, float T, float dt) {
  const float L = 0.98f * getFishScale(f), fl = VIEW_Y1 - 10.0f, e = min(1.0f, T / 1.5f); float up = 0.0f;
  if (fabsf(dgX[0] - dgX[40]) + fabsf(dgY[0] - dgY[40]) < 0.01f) for (int i = 0; i < DG_N; i++) { dgX[i] = f.x - f.turnScale * (i - 20) * L; dgY[i] = f.y; }
  for (int i = 0; i < DG_N; i++) if (dgY[i] < fl) { dgY[i] += (23.0f + 9.0f * fastSin(i * 0.10f + T * 0.9f)) * e * dt; dgX[i] += fastSin(T * 1.5f + i * 0.05f) * 5.0f * e * dt; }
  for (int i = 1; i < DG_N - 1; i++) { dgX[i] += ((dgX[i - 1] + dgX[i + 1]) * 0.5f - dgX[i]) * 0.2f; dgY[i] += ((dgY[i - 1] + dgY[i + 1]) * 0.5f - dgY[i]) * 0.2f; }
  for (int i = 0; i < DG_N; i++) {
    if (i) { const float dx = dgX[i] - dgX[i - 1], dy = dgY[i] - dgY[i - 1], k = L / (sqrtf(dx * dx + dy * dy) + 0.001f); dgX[i] = dgX[i - 1] + dx * k; dgY[i] = dgY[i - 1] + dy * k; }
    if (dgY[i] > fl) { dgY[i] = fl; if (i) { const float dy = fl - dgY[i - 1], w = sqrtf(max(0.0f, L * L - dy * dy)); dgX[i] = dgX[i - 1] + (dgX[i] < dgX[i - 1] ? -w : w); } }
    dgX[i] = constrain(dgX[i], VIEW_X0 + 6.0f, VIEW_X1 - 6.0f); up = max(up, fl - dgY[i]);
  }
  f.x = dgX[20]; f.y = CORPSE_FLOOR_Y - (up < 0.6f ? 0.0f : up);
}
// 屍體靠 d 那一邊的邊緣；拖的時候螃蟹抓著這裡
float bodyEdge(const Fish &b, float d) { if (b.species != SP_DRAGON) return b.x; float x = dgX[0]; for (float q : dgX) x = d > 0 ? max(x, q) : min(x, q); return x; }
float haulGap(const Fish &b) { return b.species == SP_DRAGON ? 13.0f : HAUL_FISH_GAP; }
void haulBody(Fish &b, float to, float d) { const float m = to - bodyEdge(b, d); b.x += m; if (b.species == SP_DRAGON) for (float &q : dgX) q += m; }

void oldHint(Fish &f, int i, float dt) {
  const bool home = goesHome(f);
  if (home) { byeT[i] = f.age >= f.maxAge ? min(1.0f, byeT[i] + dt * 0.5f) : 0.0f; return; }
  byeT[i] = 0.0f;
  if (f.sleeping || f.angryTimer > 0.0f || getLifeStage(f) != 4) { yawnT[i] = 0.0f; hintT[i] = max(hintT[i], 3.0f); return; }
  if (yawnT[i] > 0.0f) {
    const float was = yawnT[i]; yawnT[i] += dt;
    if (fabsf(f.turnScale) < 0.97f || yawnT[i] >= YAWN_SEC) yawnT[i] = 0.0f;
    else if (was < YAWN_SEC * 0.62f && yawnT[i] >= YAWN_SEC * 0.62f) bubbles[random(0, NUM_BUBBLES)] = {f.x + (f.turnScale > 0 ? 1 : -1) * 27.0f * getFishScale(f), f.y - 2.0f, 0.62f, 5.0f, 0.0f, false};      // 吐一顆大泡泡
    return;
  }
  if ((hintT[i] -= dt) > 0.0f) return;
  if (fabsf(f.turnScale) > 0.98f && f.x > VIEW_X0 + 55 && f.x < VIEW_X1 - 55 && iceHold[i] <= 0.0f && hitT[i] <= 0.0f && !mating.active && !sharkOn) { yawnT[i] = 0.001f; hintT[i] = 22.0f + random(0, 16); }
}
// 死魚慢慢沉到缸底；sleepTimer 在屍體狀態改當「躺平倒數」
void updateFishCorpse(Fish &f, float dt) {
  float &T = sinkT[&f - fishes]; const bool ice = T < 0.0f;
  if (!ice) T += dt;
  if (ice || T > 1.2f) f.sleeping = true;
  if (f.y < CORPSE_FLOOR_Y) {
    if (f.species == SP_DRAGON) sinkDragon(f, T, dt);
    else if (ice) f.y = min(CORPSE_FLOOR_Y, f.y + 58.0f * dt);
    else {                                                // 慢慢停下來，像落葉一樣左右晃著往下沉
      f.vx -= f.vx * min(1.0f, 2.2f * dt); f.tailPhase += max(0.0f, 1.2f - T) * 6.0f * dt;
      f.x = constrain(f.x + f.vx * 50.0f * dt + fastSin(T * 1.9f) * 9.0f * min(1.0f, T) * dt, VIEW_X0 + 16.0f, VIEW_X1 - 16.0f);
      f.y = min(CORPSE_FLOOR_Y, f.y + 26.0f * min(1.0f, T / 1.4f) * dt);
    }
    if (f.y >= CORPSE_FLOOR_Y) {                          // 咚！碰到缸底，揚起一點沙
      floorThud = true;
      for (int k = -3; k <= 3; k++) if (k != 0) spawnSparkleVel(f.x + k * 5.0f, VIEW_Y1 - 4.0f, k * 0.16f, -0.30f, {214, 192, 150}, 2, 20.0f, false);
    }
  }
  else if (f.sleepTimer > 0.0f) f.sleepTimer -= dt;
}
bool isCorpseSettled(const Fish &f) { return f.active && f.corpse && f.y >= CORPSE_FLOOR_Y && f.sleepTimer <= 0.0f; }

// 走向 targetX，到達時回傳 true；每次最多移動 speed * step，所以不會跳過去
bool walkCrabTo(float targetX, float speed, float step) {
  float dx = targetX - crab.x, mv = speed * step;
  crab.animPhase += 0.20f * step;
  if (fabsf(dx) <= mv) { crab.x = targetX; return true; }
  crab.vx = (dx >= 0.0f) ? speed : -speed;
  crab.x += (dx >= 0.0f) ? mv : -mv;
  return false;
}
// 手上的蛋：先放遠的那顆，再回頭放近的那顆，這樣不會踩過已經放好的蛋
int  getCarriedEgg()     { return crabSolo >= 0 ? crabSolo : ((crabEggs == 2) == (crabEggDir > 0.0f)) ? 1 : 0; }
bool isEggHeld(int i)    { return crab.mode == CRAB_DELIVER_EGGS && (crabSolo >= 0 ? (crabEggs == 1 && i == crabSolo) : i < 2 && (crabEggs == 2 || (crabEggs == 1 && i == getCarriedEgg()))); }

void updateEggDelivery(float dt, float step) {
  if (crabEggs == 0) {                                  // 都放好了：開心揮手
    crab.mode = CRAB_WAVE; crab.stateTimer = 3.0f; crab.bubbleCooldown = 0.2f;
    crab.trimCooldown = max(crab.trimCooldown, 4.0f);
    spawnHeart(crab.x, VIEW_Y1 - 30);
    return;
  }
  float pix = getCrabPixSize(crab);
  int   cur = getCarriedEgg();
  float side = (crabEggs == 2) ? crabEggDir : -crabEggDir;       // 要放下的蛋在螃蟹的哪一邊
  float slotX = getStarterEggX(cur);

  bool grabbing = (crabEggPut < 0.0f);
  if (grabbing)               crabEggPut = min(0.0f, crabEggPut + dt);             // 先把兩顆蛋掏出來
  else if (crabEggPut > 0.0f) crabEggPut += dt / 0.9f;
  else if (walkCrabTo(slotX - side * (9.0f * pix + 7.0f), 0.62f, step)) crabEggPut = 0.001f;

  // 蛋頂在兩隻鉗子上，跟著腳步輕輕晃
  float spread = max(8.0f, 6.5f * pix);
  float handH  = (int)(CRAB_H * pix) + 5.0f;
  float outK   = constrain((CRAB_DOOR_X + 4.0f - crab.x) / 16.0f, 0.0f, 1.0f);   // 洞裡矮，走出洞口才舉高
  float lowH   = min(handH, 17.0f);
  handH = lowH + (handH - lowH) * outK;
  float handY  = VIEW_Y1 - handH - fabsf(fastSin(crab.animPhase * 1.6f)) * 1.5f;
  float k      = constrain(crabEggPut, 0.0f, 1.0f);
  k = k * k * (3.0f - 2.0f * k);
  float curX = crab.x + ((crabEggs == 2) ? crabEggDir * spread : 0.0f);
  eggs[cur].x = curX + (slotX - curX) * k;
  eggs[cur].y = handY + (eggs[cur].targetY - handY) * k;
  if (crabEggs == 2) {                                  // 另一顆慢慢移到頭頂正中間
    eggs[1 - cur].x = crab.x - crabEggDir * spread * (1.0f - k);
    eggs[1 - cur].y = handY;
  }
  // 掏蛋：一直待在洞裡，右鉗在岩石後面摸出第一顆 → 在胸前直接遞給左鉗 → 再摸第二顆，兩顆都拿好才走出來
  if (grabbing) {
    float T = crabEggPut + (crabSolo >= 0 ? CRAB_SOLO_SEC : CRAB_GRAB_SEC);
    auto ramp = [&](float a, float b) { float q = constrain((T - a) / (b - a), 0.0f, 1.0f); return q * q * (3.0f - 2.0f * q); };
    float dig  = ramp(0.0f, 0.2f) - ramp(0.8f, 1.0f) + ramp(2.1f, 2.3f) - ramp(3.0f, 3.2f);   // 摸索時身體一拱一拱
    float pass = ramp(1.0f, 1.9f);
    crab.x    = CRAB_GRAB_X + fastSin(T * 10.0f) * 1.3f * dig;
    if (dig > 0.02f) crab.animPhase += 0.12f * step;
    eggs[crabSolo >= 0 ? crabSolo : 0].x = crab.x + spread * (1.0f - (crabSolo >= 0 ? 1.0f : 2.0f) * pass);
    eggs[crabSolo >= 0 ? crabSolo : 0].y = handY - 3.0f * pass * (1.0f - pass) * 4.0f;
    if (crabSolo < 0) {
    eggs[1].x = CRAB_GRAB_X + spread;                     // 第二顆還藏在岩石後面
    eggs[1].y = handY;
    }
  }
  if (crabEggPut >= 1.0f) {
    spawnBubbleAt(slotX, VIEW_Y1 - 14, false);
    crabEggs--; crabEggPut = 0.0f;
    dirtyNeedSave = true;
  }
}

// 往比較近的那一邊拖出去
float getHaulDir(float bodyX) { return (bodyX < VIEW_X0 + VIEW_W * 0.5f) ? -1.0f : 1.0f; }

// 螃蟹睡覺的 Zzz：從洞口往左上方飄，一個比一個大
void spawnCrabZzz() {
  static uint8_t n = 0;
  n = (n + 1) % 3;
  for (int i = 0; i < MAX_ZZZ; i++)
    if (!zzzs[i].active) { zzzs[i] = {true, CRAB_HOME_X - 14.0f, VIEW_Y1 - 26.0f, -0.16f, -0.30f, 125.0f, 125.0f, n}; return; }
}

void startleCrab() {
  crab.mode = CRAB_STARTLED; crab.stateTimer = 1.3f; crab.animPhase = 0.0f;
}

// 在窩裡的行為：全程從側面走進走出，不瞬移
void updateCrabAtHome(float dt, float step, bool thud, float speedMult) {
  bool bodyWaiting = false;
  for (int i = 0; i < MAX_FISH; i++) if (isCorpseSettled(fishes[i])) bodyWaiting = true;
  int  nyeSec = 0, nyeYr = 0;
  bool called = bodyWaiting || getNewYearShowState(nyeSec, nyeYr) != 0;   // 有事要做，該出門了

  if (thud && crab.mode != CRAB_STARTLED && crab.mode != CRAB_LEAVE_HOME) { startleCrab(); return; }

  if (crab.mode == CRAB_GO_HOME) {
    if (called) crab.mode = CRAB_LEAVE_HOME;
    else if (walkCrabTo(CRAB_HOME_X, 0.55f * speedMult, step)) {
      bool sleepy = (crabSleepIn <= 0.0f);
      crab.mode = sleepy ? CRAB_HOME_SLEEP : CRAB_HOME_REST;
      crab.stateTimer = sleepy ? CRAB_SLEEP_SEC : 18.0f + random(0, 25);
      crab.bubbleCooldown = 1.0f; crab.animPhase = 1.0f;
      if (sleepy) crabSleepIn = CRAB_SLEEP_GAP_MIN + (random(0, 101) / 100.0f) * (CRAB_SLEEP_GAP_MAX - CRAB_SLEEP_GAP_MIN);
    }
  } else if (crab.mode == CRAB_HOME_REST || crab.mode == CRAB_HOME_SLEEP) {
    crab.animPhase += ((crab.mode == CRAB_HOME_SLEEP) ? 2.0f : 1.4f) * dt;
    crab.stateTimer -= dt; crab.bubbleCooldown -= dt;
    if (crab.bubbleCooldown <= 0.0f) {
      if (crab.mode == CRAB_HOME_SLEEP) { spawnCrabZzz(); crab.bubbleCooldown = 1.1f; }
      else                              { spawnBubbleAt(CRAB_HOME_X - 12.0f, VIEW_Y1 - 14, false);      crab.bubbleCooldown = 5.0f + random(0, 4); }
    }
    if (crab.stateTimer <= 0.0f || called) {
      crab.mode = CRAB_LEAVE_HOME;
    }
  } else if (crab.mode == CRAB_STARTLED) {
    crab.animPhase += 9.0f * dt; crab.stateTimer -= dt;
    if (crab.stateTimer <= 0.0f) crab.mode = CRAB_LEAVE_HOME;
  } else {                                                // CRAB_LEAVE_HOME：從左邊洞口走出來才恢復平常的行動
    if (walkCrabTo(CRAB_DOOR_X, called ? 0.72f : 0.5f, step)) {
      crab.mode = CRAB_WALK; crab.vx = -0.45f; crab.stateTimer = 2.5f; crab.targetBlade = -1;
    }
  }
}

// 螃蟹被神龍載走：停在原地（還沒發現）→ 被載起來跳到背上 → 一路驚慌 → 掉下來 → 驚魂未定
void updateCrabRide(float dt, float step) {
  if (crabRide != 1) crab.animPhase += 0.45f * step;
  crabRideT += dt;
  if (crabRide >= 1 && crabRide <= 3 && dgAct != DA_RIDE) {  // 龍中途跑去做別的事（吃飼料、睡覺、飛昇…）
    if (crabRide == 1) crabRide = 0;                      // 還沒被載到，當作沒事
    else dropCrab();
  }
  if (crabRide == 2 && crabRideT >= 0.55f) { crabRide = 3; crabRideT = 0.0f; }
  if (crabRide == 3 && chance(14)) spawnBubbleAt(crab.x, VIEW_Y1 - crabLift - 14.0f, false);        // 嚇到一直吐泡泡
  if (crabRide == 4) {                                    // 往下掉：在水裡越掉越快，但有阻力
    crabFallV = min(82.0f, crabFallV + 150.0f * dt);
    crabLift -= crabFallV * dt;
    crab.x = constrain(crab.x + crab.vx * step, VIEW_X0 + 18.0f, VIEW_X1 - 18.0f);
    if (crabLift <= 0.0f) {
      crabLift = 0.0f;
      if (crabFallV > 45.0f) {                            // 著地彈一下
        for (int k = 0; k < 7; k++) spawnSparkleVel(crab.x + (k - 3) * 4.0f, VIEW_Y1 - 4, (k - 3) * 0.22f, -0.35f - random(0, 5) * 0.1f, {214, 190, 140}, 2, 22.0f, false);
        crabFallV = -38.0f;
      } else if (crabFallV >= 0.0f) { crabRide = 5; crabRideT = 0.0f; crab.vx = 0.0f; }
    }
  }
  if (crabRide == 5 && crabRideT >= 1.9f) {
    crabRide = 0;
    crab.mode = CRAB_WALK; crab.targetBlade = -1;
    crab.stateTimer = 2.5f; crab.vx = (random(0, 2) == 0 ? 1.0f : -1.0f) * 0.62f;                   // 趕快跑掉
  }
  if (crabRide == 0 && crab.mode == CRAB_RIDE) { crab.mode = CRAB_WALK; crab.stateTimer = 1.0f; }
}

void updateGrassAndCrab(float dt, float step) {
  bool thud = floorThud; floorThud = false;
  if (crabSleepIn < 0.0f) crabSleepIn = CRAB_SLEEP_GAP_MIN + (random(0, 101) / 100.0f) * (CRAB_SLEEP_GAP_MAX - CRAB_SLEEP_GAP_MIN);
  crabSleepIn = max(0.0f, crabSleepIn - gSlowDt);
  int overgrownIdx = -1;
  float tallestExcess = 0.0f;
  for (int i = 0; i < NUM_BLADES; i++) {
    if (blades[i].height < blades[i].maxHeight) blades[i].height = min(blades[i].maxHeight, blades[i].height + GRASS_GROW_PER_SEC * gSlowDt);
    float excess = blades[i].height - blades[i].trimHeight;
    if (excess >= 0.0f && excess >= tallestExcess) { tallestExcess = excess; overgrownIdx = i; }
    if (!(crab.active && crab.mode == CRAB_HIDE && crab.targetBlade == i)) blades[i].grabBend *= max(0.0f, 1.0f - 0.10f * gFrameScale);
  }

  if (!crab.active) {
    crab.respawnTimer += dt;
    if (crab.respawnTimer >= 5.0f) { spawnBabyCrab(); saveProgress(); }
    return;
  }
  if (crab.dying) {
    crab.dyingProgress += dt / 3.5f;
    if (chance(10)) spawnBubbleAt(crab.x, VIEW_Y1 - 12, true);
    if (crab.dyingProgress >= 1.0f) {
      corpseCrab = crab;
      corpseCrab.active = true;
      corpseCrab.dying = false;
      corpseCrab.corpse = true;
      corpseCrab.mode = CRAB_HIDE;
      spawnCrabFromOutside();
      dirtyNeedSave = true;
    }
    return;
  }

  crab.age += gSlowDt;
  if (crab.animPhase >= 1024.0f) crab.animPhase -= 1024.0f;
  if (crab.trimCooldown > 0.0f) crab.trimCooldown = max(0.0f, crab.trimCooldown - dt);
  // 進場或搬運途中不會老死，等工作做完再說，才不會把屍體丟在半路
  bool crabBusy = (crab.mode >= CRAB_SEEK_FISH);
  if (crab.age >= crab.maxAge && !crabBusy) { crab.dying = true; crab.dyingProgress = 0.0f; spawnBubbleAt(crab.x, VIEW_Y1 - 12, true); return; }

  float speedMult = ((crab.age / crab.maxAge) > 0.80f) ? 0.55f : 1.0f;
  if (updateCrabSnow(dt)) return;                         // 被雪球埋住了
  if (crab.mode == CRAB_FIND_EGGS) {                      // 鑽進去，直到右半邊身體被岩石擋住，開始掏蛋
    if (walkCrabTo(CRAB_GRAB_X, 0.60f, step)) { if (countTotalPopulation() > 0) beginHolidayEgg(); else beginEggDelivery(); dirtyNeedSave = true; }
    return;
  }
  if (crab.mode == CRAB_RIDE) { updateCrabRide(dt, step); return; }
  if (crab.mode >= CRAB_GO_HOME) { updateCrabAtHome(dt, step, thud, speedMult); return; }
  if (crab.mode == CRAB_DELIVER_EGGS) { updateEggDelivery(dt, step); return; }
  if (crab.mode == CRAB_FETCH_EGGS) {
    if (walkCrabTo(CRAB_DOOR_X, 0.72f, step)) crab.mode = CRAB_FIND_EGGS;
    return;
  }
  if (crab.mode == CRAB_ENTER) {
    if (corpseCrab.active) {                           // 先走到屍體靠出口的那一側，再開始拖
      float exitDir = getHaulDir(corpseCrab.x);
      if (walkCrabTo(corpseCrab.x + exitDir * HAUL_CRAB_GAP, 0.72f, step)) {
        crab.vx = exitDir * 0.72f;
        crab.mode = CRAB_HAUL_CRAB;
      }
    } else if (walkCrabTo(crab.vx >= 0.0f ? VIEW_X0 + 22.0f : VIEW_X1 - 22.0f, 0.72f, step)) {
      crab.mode = CRAB_WALK;
      crab.stateTimer = 2.0f;
    }
    return;
  }
  if (crab.mode == CRAB_HAUL_CRAB) {
    crab.x += crab.vx * 0.72f * step;
    crab.animPhase += 0.24f * step;
    corpseCrab.x = crab.x - (crab.vx >= 0.0f ? 1.0f : -1.0f) * HAUL_CRAB_GAP;
    if (corpseCrab.x < VIEW_X0 - 28.0f || corpseCrab.x > VIEW_X1 + 28.0f) {
      corpseCrab.active = false;
      crab.mode = CRAB_ENTER;
      crab.vx = (crab.x < VIEW_X0 ? 1.0f : -1.0f) * 0.72f;
    }
    return;
  }
  if (crab.mode == CRAB_SEEK_FISH) {
    int idx = crab.targetBlade;
    if (idx < 0 || idx >= MAX_FISH || !fishes[idx].active || !fishes[idx].corpse) {
      crab.mode = CRAB_WALK;
      crab.targetBlade = -1;
    } else {
      Fish &body = fishes[idx];
      float exitDir = getHaulDir(body.x);              // 先繞過魚走到靠出口的那一側，再開始拖
      if (walkCrabTo(bodyEdge(body, exitDir) + exitDir * haulGap(body), 0.62f, step)) {
        crab.vx = exitDir * 0.72f;
        crab.mode = CRAB_HAUL_FISH;
      }
      return;
    }
  }
  if (crab.mode == CRAB_HAUL_FISH) {
    int idx = crab.targetBlade;
    if (idx < 0 || idx >= MAX_FISH || !fishes[idx].active || !fishes[idx].corpse) {
      crab.mode = CRAB_WALK;
      crab.targetBlade = -1;
    } else {
      Fish &body = fishes[idx];
      float dir = (crab.vx >= 0.0f) ? 1.0f : -1.0f;
      crab.x += crab.vx * 0.72f * step;
      crab.animPhase += 0.24f * step;
      haulBody(body, crab.x - dir * haulGap(body), dir); const float tail = bodyEdge(body, -dir);
      const float halfW = FISH_W * 2.0f * 0.5f + 4.0f;   // 成魚半個身體寬＋外框，整條離開畫面才消失
      if (tail < VIEW_X0 - halfW || tail > VIEW_X1 + halfW) {
        body.active = false;
        body.corpse = false;
        crab.mode = CRAB_ENTER;
        crab.targetBlade = -1;
        crab.vx = -dir * 0.72f;
        dirtyNeedSave = true;
      }
      return;
    }
  }

  if (crab.mode == CRAB_WALK) {
    int corpseIdx = -1;
    float nearest = 999999.0f;
    for (int i = 0; i < MAX_FISH; i++) {
      if (!isCorpseSettled(fishes[i])) continue;            // 還在下沉或剛落地的先不管
      float d = fabsf(fishes[i].x - crab.x);
      if (d < nearest) { nearest = d; corpseIdx = i; }
    }
    if (corpseIdx >= 0) {
      crab.mode = CRAB_SEEK_FISH;
      crab.targetBlade = corpseIdx;
      crab.stateTimer = 0.0f;
      return;
    }
  }

  int nyeSec = 0, nyeYr = 0;
  if (getNewYearShowState(nyeSec, nyeYr) == 2 && crab.mode != CRAB_WAVE) {
    crab.mode = CRAB_WAVE; crab.stateTimer = 2.0f; crab.bubbleCooldown = 0.2f;
  }
  if (overgrownIdx >= 0 && crab.trimCooldown <= 0.0f && crab.mode != CRAB_TRIM) {
    crab.mode = CRAB_TRIM; crab.targetBlade = overgrownIdx; crab.stateTimer = 2.0f;
  }

  if (crab.mode == CRAB_TRIM && crab.targetBlade >= 0) {
    GrassBlade &gb = blades[crab.targetBlade];
    float distX = gb.baseX - crab.x;
    if (fabsf(distX) > 6.0f) { crab.x += ((distX > 0) ? 0.62f : -0.62f) * speedMult * step; crab.animPhase += 0.22f * speedMult * step; }
    else {
      crab.animPhase += 0.34f * step; crab.stateTimer -= dt;
      if (crab.stateTimer <= 0.0f) {
        spawnTrimLeaves(gb.baseX, VIEW_Y1 - gb.height * 0.72f, gb.colLight);
        gb.height = max(gb.minHeight, gb.height - 26.0f);
        spawnHeart(crab.x, VIEW_Y1 - 24);
        crab.trimCooldown = CRAB_TRIM_CD_SEC; crab.mode = CRAB_WALK; crab.targetBlade = -1;
        crab.stateTimer = 2.5f; crab.vx = (random(0, 2) == 0 ? 1.0f : -1.0f) * 0.45f;
      }
    }
  } else if (crab.mode == CRAB_HIDE && crab.targetBlade >= 0) {
    GrassBlade &gb = blades[crab.targetBlade];
    float distX = gb.baseX - crab.x;
    if (fabsf(distX) > 3.0f) { crab.x += ((distX > 0) ? 0.48f : -0.48f) * speedMult * step; crab.animPhase += 0.16f * speedMult * step; }
    else {
      float targetBend = (crab.x < (VIEW_X0 + VIEW_W * 0.5f)) ? 7.0f : -7.0f;
      gb.grabBend += (targetBend - gb.grabBend) * min(1.0f, 0.14f * gFrameScale);
      crab.stateTimer -= dt;
      if (crab.stateTimer <= 0.0f) {
        crab.mode = CRAB_WALK; crab.targetBlade = -1;
        crab.stateTimer = 2.5f + random(0, 25) * 0.1f; crab.vx = (random(0, 2) == 0 ? 1.0f : -1.0f) * 0.45f;
      }
    }
  } else if (crab.mode == CRAB_WAVE) {
    crab.animPhase += 0.12f * speedMult * step; crab.bubbleCooldown -= dt;
    if (crab.bubbleCooldown <= 0.0f) { spawnBubbleAt(crab.x + 2, VIEW_Y1 - 18, false); crab.bubbleCooldown = 0.85f; }
    crab.stateTimer -= dt;
    if (crab.stateTimer <= 0.0f) {
      crab.mode = CRAB_WALK; crab.stateTimer = 2.2f + random(0, 25) * 0.1f;
      crab.vx = (random(0, 2) == 0 ? 1.0f : -1.0f) * 0.45f;
    }
  } else {
    crab.stateTimer -= dt;
    if (crab.stateTimer <= 0.0f) {
      int  r = random(0, 100);
      bool canGoHome = crab.x <= CRAB_DOOR_X && countTotalPopulation() > 0;   // 要在洞口左邊才走得進去
      if (canGoHome && (crabSleepIn <= 0.0f || r < 12)) {
        crab.mode = CRAB_GO_HOME; crab.targetBlade = -1; crab.vx = 0.0f;   // 先停住，下一步才走進洞
      } else if (r < 48) {
        int fgIndices[NUM_BLADES], fgCnt = 0;
        for (int i = 0; i < NUM_BLADES; i++) if (!blades[i].isBackLayer) fgIndices[fgCnt++] = i;
        crab.mode = CRAB_HIDE; crab.targetBlade = fgIndices[random(0, fgCnt)]; crab.stateTimer = 4.0f + random(0, 25) * 0.1f;
      } else if (r < 75) {
        crab.mode = CRAB_WAVE; crab.bubbleCooldown = 0.15f; crab.stateTimer = 3.2f + random(0, 20) * 0.1f;
      } else {
        crab.mode = CRAB_WALK; crab.vx = (random(0, 2) == 0 ? 1.0f : -1.0f) * (0.40f + random(0, 4) * 0.08f);
        crab.stateTimer = 2.5f + random(0, 25) * 0.1f;
      }
    }
    crab.x += crab.vx * speedMult * step; crab.animPhase += 0.16f * speedMult * step;
    if (crab.x > VIEW_X1 - 18.0f) crab.vx = -fabsf(crab.vx);
    if (crab.x < VIEW_X0 + 18.0f) crab.vx =  fabsf(crab.vx);
  }
}

void updateTankJelly(float dt, float step) {
  if (updateJellyAct(dt, step)) return;
  tankJelly.pulsePhase += dt * 2.4f;
  if (tankJelly.pulsePhase > 6.2831853f) tankJelly.pulsePhase -= 6.2831853f;
  tankJelly.wander += dt * 0.11f;
  if (tankJelly.wander > 6.2831853f) tankJelly.wander -= 6.2831853f;

  // 收縮時噴水往上衝，張開後慢慢往下飄；衝的力道依想待的深度調整
  float goalY  = WATER_SURFACE_Y + 66.0f + fastSin(tankJelly.wander) * 38.0f;
  float squirt = max(0.0f, fastSin(tankJelly.pulsePhase + 0.5f));
  float thrust = 0.80f + constrain((tankJelly.y - goalY) * 0.012f, -0.45f, 0.45f);
  tankJelly.vy    += (0.20f - squirt * squirt * thrust - tankJelly.vy) * min(1.0f, 0.12f * step);
  tankJelly.drift += (tankJelly.vx - tankJelly.drift) * min(1.0f, 0.025f * step);
  tankJelly.x += tankJelly.drift * (0.6f + squirt * 0.9f) * step;
  tankJelly.y += tankJelly.vy * step;
  if (tankJelly.x < VIEW_X0 + 22.0f) { tankJelly.x = VIEW_X0 + 22.0f; tankJelly.vx =  0.22f + random(0, 4) * 0.04f; }
  if (tankJelly.x > VIEW_X1 - 22.0f) { tankJelly.x = VIEW_X1 - 22.0f; tankJelly.vx = -(0.22f + random(0, 4) * 0.04f); }
  if (tankJelly.y < WATER_SURFACE_Y + 26.0f) tankJelly.y = WATER_SURFACE_Y + 26.0f;
  if (tankJelly.y > VIEW_Y1 - 68.0f)         tankJelly.y = VIEW_Y1 - 68.0f;
}

// ================= 跨年魚群慶祝行為（倒數聚集期待 → 煙花開心跳躍噴愛心） =================
bool nyeFishCelebrate(Fish &f, int idx, float dt, float step, float t) {
  int secLeft = 0, yr = 0;
  int st = getNewYearShowState(secLeft, yr);
  if (st == 0) return false;

  f.sleeping = false;
  float cx = VIEW_X0 + VIEW_W * 0.5f;

  if (st == 1) {
    // 10 秒倒數：全員游到中下層排開面向中央、微微上下雀躍等待
    float tx = VIEW_X0 + 36.0f + ((idx * 31) % (VIEW_W - 72));
    float ty = VIEW_Y1 - 52.0f - (idx % 3) * 18.0f + fastSin(t * 7.0f + idx) * 3.0f;
    f.x += (tx - f.x) * min(1.0f, 0.045f * step);
    f.y += (ty - f.y) * min(1.0f, 0.045f * step);
    f.targetVx = (cx >= f.x) ? 0.8f : -0.8f;
    f.vx = f.targetVx;
    f.tailPhase += 0.36f * step;
  } else {
    // 跨年煙花秀：開心畫 8 字／橢圓繞圈＋歡呼小跳躍＋隨機冒愛心與星光！
    float ang = t * (2.1f + (idx % 3) * 0.35f) + idx * 1.15f;
    float rx  = 60.0f + (idx % 3) * 12.0f;
    float ry  = 24.0f + (idx % 2) * 12.0f;
    float tx  = cx + fastCos(ang) * rx;
    float hop = fabsf(fastSin(t * 5.2f + idx * 1.3f)) * 9.0f; // 開心彈跳
    float ty  = constrain(VIEW_Y1 - 68.0f + fastSin(ang * 2.0f) * ry - hop,
                          WATER_SURFACE_Y + 46.0f, (float)(VIEW_Y1 - 30));

    float dx = tx - f.x;
    f.x += dx * min(1.0f, 0.08f * step);
    f.y += (ty - f.y) * min(1.0f, 0.08f * step);
    f.targetVx = (dx >= 0.0f) ? 1.2f : -1.2f;
    f.vx = f.targetVx;
    f.tailPhase += 0.52f * step;

    if (chance(48)) spawnHeart(f.x, f.y - 14.0f);
    if (chance(32)) {
      RGB sc = hsvToRgb(fmodf(t * 110.0f + idx * 55.0f, 360.0f), 0.85f, 1.0f);
      spawnSparkleVel(f.x, f.y, random(-6, 7) * 0.08f, -0.55f, sc, 2, 24.0f, false);
    }
    if (chance(65)) spawnBubbleAt(f.x, f.y - 6.0f, false);
  }

  // 保持 3D 平滑轉身
  float wantDir = (f.targetVx >= 0.0f) ? 1.0f : -1.0f;
  if (f.turnScale < wantDir)      f.turnScale = min(wantDir, f.turnScale + 5.2f * dt);
  else if (f.turnScale > wantDir) f.turnScale = max(wantDir, f.turnScale - 5.2f * dt);
  return true;
}

// 從現在的深度上下隨機挑一個新深度，不會超出水面和水底。
// 注意：constrain 是巨集，會把裡面的 random() 重算好幾次，檢查的和最後用的不是同一個數；一定要先存成變數
float pickDepth(const Fish &f, int range) {
  float y = f.baseY + random(-range, range + 1);
  return constrain(y, WATER_SURFACE_Y + 26.0f, (float)(VIEW_Y1 - 46));
}

float bedT[MAX_FISH] = {}, sleepGap = 0.0f;                 // 想睡但太擠，找了多久；離下一條可以睡還有幾秒
inline float nodSec(const Fish &f) { return f.species == SP_DRAGON ? 6.67f : 4.0f; }      // 從開始想睡到睡著；神龍要盤起來，慢一點
inline float nodGo(const Fish &f, float n) { n = (1.0f - n) * (1.0f - n); return f.species == SP_DRAGON ? n * n : n; }      // 想睡時游多快
// 睡著時佔多大
void bedSize(const Fish &f, float &x, int &w, int &h) { const float s = max(0.6f, getFishScale(f)); x = f.x; if (f.species == SP_DRAGON) { w = DG_CURL ? 34 : 48; h = DG_CURL ? 22 : 17; x -= f.turnScale >= 0 ? 15 : -15; } else { w = (int)(27 * s); h = (int)(16 * s); } }
// 兩條碰在一起嗎：0 = 沒有、1 = 碰到一點、2 = 幾乎疊在一起
int bedTouch(const Fish &a, const Fish &b) {
  float x, u; int w, h, v, g; bedSize(a, x, w, h); bedSize(b, u, v, g);
  const int ox = w + v - (int)fabsf(x - u), oy = h + g - (int)fabsf(a.baseY - b.baseY); if (ox <= 0 || oy <= 0) return 0;
  return ox > min(w, v) && oy > min(h, g) ? 2 : 1;
}
bool dozing(int j) { return fishes[j].active && !fishes[j].corpse && (fishes[j].sleeping || (nodOn >> j & 1)); }
// 可以在這裡睡嗎：最多兩條靠在一起，而且不能整條疊住
bool isFishNightSleepTime(int idx, const Fish &f);
bool dragonFirst(int i) {                                 // 神龍最佔位子，先讓牠睡
  if (fishes[i].species == SP_DRAGON || !isFishNightSleepTime(i, fishes[i])) return false;
  for (int j = 0; j < MAX_FISH; j++) { const Fish &d = fishes[j]; if (d.active && !d.dying && !d.corpse && d.species == SP_DRAGON && !dozing(j) && bedT[j] < 40.0f && d.noSleep <= 0.0f && d.fullness >= HUNGRY_THRESHOLD && isFishNightSleepTime(j, d)) return true; }
  return false;
}
void seekBed(int i, float dt) {                           // 想睡卻太擠：游去比較空的深度
  if (dragonFirst(i)) return;
  Fish &f = fishes[i]; const float was = bedT[i], per = f.species == SP_DRAGON ? 0.08f : 0.2f; bedT[i] += dt;
  if (f.species == SP_DRAGON) {                           // 神龍要平平地游，身體直了才盤得起來
    if (was <= 0.0f) f.depthGoal = f.baseY;
    f.targetVx = f.targetVx < 0.0f ? -0.5f : 0.5f;      // 游慢一點，滑行也短一點
    dgActWait = max(dgActWait, 3.0f);
  }
  if (was < 5.0f || (int)(was * per) == (int)(bedT[i] * per)) return;
  Fish q = f; float best = 1e9f; const float top = WATER_SURFACE_Y + 26.0f, room = (float)(VIEW_Y1 - 48) - top;
  for (int k = 0; k < 9; k++) { q.baseY = top + room * k * 0.125f; float bad = fabsf(q.baseY - f.baseY) * 0.02f + (f.species == SP_DRAGON ? 0.0f : random(0, 40) * 0.01f); for (int j = 0; j < MAX_FISH; j++) if (j != i && dozing(j)) bad += bedTouch(q, fishes[j]) * 2; if (bad < best) { best = bad; f.depthGoal = q.baseY; } }
  f.roamTimer = max(f.roamTimer, 5.0f); if (fabsf(f.depthGoal - f.baseY) < 9.0f) f.depthGoal = f.baseY;
}
bool canSleepHere(int i) {
  const float q = 1.0f - nodT[i]; const bool on = nodOn >> i & 1;
  if (!on && (sleepGap > 0.0f || fishes[i].targetVx * fishes[i].turnScale <= 0.0f || fabsf(fishes[i].turnScale) < 0.98f || fabsf(fishes[i].y - fishes[i].baseY) > 8.0f)) return false;
  { const LimFx *L = limOf(i); if (!on && ((fishes[i].species == SP_DRAGON && dgAct != DA_NONE) || (L && L->a > 0.0f) || i == gateFish || yawnT[i] > 0.0f || iceHold[i] > 0.0f || hitT[i] > 0.0f)) return false; }      // 動作做完才睡
  if (!on && dragonFirst(i)) return false;
  Fish f = fishes[i]; const bool tired = bedT[i] > 50.0f; // 找了一陣子：可以三條靠在一起；找太久就更寬鬆，但永遠不能疊住
  f.x += nodV[i] * 66.7f * q * nodGo(f, nodT[i]); const float edge = f.species == SP_DRAGON ? 46.0f : 34.0f; if (f.x < VIEW_X0 + edge || f.x > VIEW_X1 - edge) return false;
  if (f.species == SP_DRAGON && ((!on && nodT[i] > 0.0f) || (f.turnScale > 0.0f ? f.x > VIEW_X1 - 78.0f : f.x < VIEW_X0 + 78.0f))) return false;      // 前面要留位子，起床時才游得出來
       // 慢下來還會往前滑一段
  if (!on && f.species == SP_DRAGON) { if (nodV[i] * f.turnScale < 0.24f || fabsf(f.y - f.baseY) > 5.0f || fabsf(f.depthGoal - f.baseY) > 8.0f || (dgX[0] - dgX[8]) * f.turnScale < 5.0f) return false; float lo = dgY[0], hi = dgY[0]; for (int k = 8; k < DG_N; k += 8) { lo = min(lo, dgY[k]); hi = max(hi, dgY[k]); } if (hi - lo > 24.0f || (dgX[0] - dgX[DG_N - 1]) * f.turnScale < 50.0f) return false; }      // 神龍還在轉彎時不睡
  uint8_t g = 0;                                          // 和我連成一堆的魚
  for (int j = 0; j < MAX_FISH; j++) if (j != i && dozing(j)) { const int k = bedTouch(f, fishes[j]); if (k == 2) return false; if (k) g |= 1 << j; }
  for (int p = 0; p < 3; p++) for (int a = 0; a < MAX_FISH; a++) if (g >> a & 1) for (int b = 0; b < MAX_FISH; b++) if (b != a && b != i && dozing(b) && bedTouch(fishes[a], fishes[b])) g |= 1 << b;
  if (__builtin_popcount(g) > (bedT[i] > 150.0f ? 6 : tired ? 2 : 1)) return false;
  return true;
}
// 慢慢睡著：回傳 true 的那一刻才真的睡著
bool dozeOff(int i, float dt) {
  if (!(nodOn >> i & 1)) { if (!canSleepHere(i)) return false; nodOn |= 1 << i; restOn &= ~(1 << i); sleepGap = 6.0f + random(0, 8); fishes[i].depthGoal = fishes[i].baseY; }
  const float was = nodT[i]; nodT[i] += dt / nodSec(fishes[i]);
  if (was < 0.5f && nodT[i] >= 0.5f && !canSleepHere(i)) { nodOn &= ~(1 << i); sleepGap = 0.0f; return false; }      // 發現會太擠，再游一下
  if (nodT[i] < 1.0f) return false;
  nodT[i] = 1.0f; nodOn &= ~(1 << i); bedT[i] = 0.0f; return true;
}
// 游一段就停下來休息幾秒，再慢慢游走
void restNow(Fish &f, int i, float dt, bool turning) {
  const LimFx *L = limOf(i); const uint8_t me = 1 << i;
  const bool busy = turning || sharkOn || gateK > 0.0f || i == gateFish || mating.active || (nodOn & me) || iceHold[i] > 0.0f || hitT[i] > 0.0f || yawnT[i] > 0.0f || (f.species == SP_DRAGON ? dgActWait < 1.5f : L && (L->a > 0.0f || L->wait < 4.0f));
  restT[i] -= dt;
  if (restOn & me) { if (busy || restT[i] <= 0.0f) { restOn &= ~me; restT[i] = 12.0f + random(0, 26); } }
  else if (restT[i] <= 0.0f && !busy && f.x > VIEW_X0 + 42 && f.x < VIEW_X1 - 42) { restOn |= me; restT[i] = 5.0f + random(0, 6); f.depthGoal = f.baseY; }
}
// 隨機游泳：每隔幾秒換一種游法——斜著往上、斜著往下、平平地游、慢慢漂，有時順便回頭
void roamFish(Fish &f, float dt) {
  f.roamTimer -= dt;
  if (f.roamTimer > 0.0f) return;
  const float top = WATER_SURFACE_Y + 26.0f, bottom = (float)(VIEW_Y1 - 46);
  float dir  = (f.targetVx >= 0.0f) ? 1.0f : -1.0f;
  float r    = random(0, 101) * 0.01f;
  int   pick = random(0, 10);
  if (pick < 6) {                                         // 斜上或斜下：已經很高就往下，很低就往上，中間隨機
    float room = (f.baseY - top) / (bottom - top);
    bool  up   = random(0, 100) < (int)(room * 100.0f);
    f.depthGoal = constrain(f.baseY + (up ? -1.0f : 1.0f) * (45.0f + 65.0f * r), top, bottom);
    f.climb     = 0.32f + random(0, 41) * 0.01f;          // 有時緩、有時陡
    f.targetVx  = dir * (0.70f + 0.35f * r);
    f.roamTimer = 2.2f + 2.4f * r;
  } else if (pick < 8) {                                  // 平游
    f.depthGoal = pickDepth(f, 12);
    f.climb     = 0.20f;
    f.targetVx  = dir * (0.75f + 0.35f * r);
    f.roamTimer = 2.0f + 2.5f * r;
  } else {                                                // 慢慢漂
    f.depthGoal = pickDepth(f, 18);
    f.climb     = 0.14f;
    f.targetVx  = dir * (0.34f + 0.16f * r);
    f.roamTimer = 1.5f + 1.8f * r;
  }
  if (random(0, 100) < 16 && f.x > VIEW_X0 + 70 && f.x < VIEW_X1 - 70) f.targetVx = -f.targetVx;
}

// 身體朝哪裡就往哪裡游：轉彎時不會馬上倒退，而是先往前繞過去再回頭，彎裡稍微加速
void swimAlongSpine(Fish &f, float rate, float step) {
  float bend = min(1.0f, fabsf(f.spine[0] - f.spine[7]));
  float want = (fabsf(f.targetVx) + 0.45f * bend) * fastSin(f.spine[2] * 1.5707963f);
  f.vx += (want - f.vx) * min(1.0f, (rate + 0.25f * bend) * step);
}

// 依照實際移動算出抬頭／低頭的斜度：不管是散步、追食物還是求偶都一樣自然
void updateSwimPose(float step) {
  static float lastY[MAX_FISH];
  if (step <= 0.0f) return;
  for (int i = 0; i < MAX_FISH; i++) {
    Fish &f = fishes[i];
    float moved = (f.y - lastY[i]) / step;
    lastY[i] = f.y;
    if (!f.active || f.dying || f.corpse) { f.vy = 0.0f; f.pitch = f.corpse ? f.pitch - f.pitch * min(1.0f, 0.08f * step) : 0.0f; for (int k = 0; k < 8; k++) f.spine[k] = f.turnScale; continue; }
    float pass = min(0.9f, 0.25f * step);                 // 轉彎從頭往尾巴一節一節傳過去
    for (int k = 7; k > 0; k--) f.spine[k] += (f.spine[k - 1] - f.spine[k]) * pass;
    f.spine[0] = f.turnScale;
    rollTurnSide(f);
    if (fabsf(moved) > 4.0f) continue;                    // 剛出現的魚，這一幀不算
    f.vy += (moved - f.vy) * min(1.0f, 0.15f * step);
    float tilt = (f.species == SP_DRAGON) ? 0.34f : 0.52f;
    float want = f.sleeping ? 0.0f : constrain(f.vy * ((f.species == SP_DRAGON) ? 0.55f : 0.72f), -tilt, tilt);
    f.pitch += (want - f.pitch) * min(1.0f, 0.08f * step);
  }
}

// ================= 主生態更新（魚缸模式） =================
void updateEcosystem(float dt, float t) {
  float step = dt * 50.0f;

  // 年齡可達數十萬秒，float 在那個大小加不動 0.03 秒（會變快、變慢甚至永遠不老），所以攢滿 0.25 秒才加一次
  static float slowAcc = 0.0f;
  slowAcc += dt;
  gSlowDt = 0.0f;
  while (slowAcc >= 0.25f) { slowAcc -= 0.25f; gSlowDt += 0.25f; }

  updateGrassAndCrab(dt, step);
  updateTankJelly(dt, step);
  pumpSend();
  updateShark(dt, step);
  gateTick(dt);
  pumpSend();
  updateLimited(dt);
  updateVoid(dt); updateFishSkin(dt); updateBreathHit(dt);
  updateHolidayEgg(dt);
  presentStep(false);

  for (int i = 0; i < MAX_EGGS; i++) {
    if (!eggs[i].active || isEggHeld(i)) continue;        // 還抱在螃蟹手上的蛋不會掉、也不會孵
    if (eggs[i].y < eggs[i].targetY) eggs[i].y = min(eggs[i].targetY, eggs[i].y + 18.0f * dt);
    else {
      if (!starEggStep(i, dt)) eggs[i].timer += dt;
      if (eggs[i].timer >= eggs[i].hatchTime) { if (hatchEgg(i)) saveProgress(); } // 沒孵成功就不存檔，否則會每張畫面都寫 Flash
    }
  }

  for (auto &h : hatchShells) if (h.active && (h.t += dt) >= 1.5f) h.active = false;
  {                                                       // 龍捲風碰到水面就把水捲起來；龍飛走後像彈簧一樣晃回平的
    const Fish *dg = tornadoDragon(); const float h = min(dt, 0.05f), want = dg ? dgEase((dg->dyingProgress - 0.58f) / 0.10f) * (1.0f - dgEase((dg->dyingProgress - 0.95f) / 0.05f)) : 0.0f;
    if (dg) waterCurlX = tornadoX(WATER_SURFACE_Y, t);
    waterCurlV += ((want - waterCurl) * 30.0f - waterCurlV * 3.4f) * h; waterCurl = constrain(waterCurl + waterCurlV * h, -0.6f, 1.1f);
    if (!dg && fabsf(waterCurl) < 0.01f && fabsf(waterCurlV) < 0.05f) waterCurl = waterCurlV = 0.0f;
    if (waterCurl > 0.5f && chance(55)) { const float d = random(0, 2) ? 1.0f : -1.0f; spawnSparkleVel(waterCurlX + d * CURL_R, WATER_SURFACE_Y - CURL_UP * waterCurl, d * (0.7f + random(0, 8) * 0.1f), -0.25f - random(0, 5) * 0.1f, {190, 236, 255}, 1, 22.0f, false); }
  }
  for (int i = 0; i < MAX_FOOD; i++) {
    if (!foods[i].active) continue;
    foods[i].y += foods[i].vy * step * (foods[i].enteredWater ? 0.78f + 0.40f * fabsf(fastSin(t * 2.6f + foods[i].phase)) : 1.0f);      // 晃到兩邊時沉得慢，經過中間時快一點
    if (!foods[i].enteredWater && foods[i].y >= getWaveY(foods[i].x, t)) {
      foods[i].enteredWater = true; foods[i].vy = 0.45f + random(0, 5) * 0.05f;
      spawnRipple(foods[i].x, 14.0f); for (int k = -1; k <= 1; k++) spawnSparkleVel(foods[i].x + k * 3, foods[i].y - 2, k * 0.35f, -0.85f + abs(k) * 0.25f, {190, 232, 255}, 1, 14.0f, false);
    }
    if (foods[i].y > VIEW_Y1 - 6) foods[i].active = false;
  }

  tryStartMating();
  updateMating(dt, step);

  dgFrameNo++;
  bool dgActStale = (dgActFrame + 1 != dgFrameNo);
  sleepGap = max(0.0f, sleepGap - dt); gateWait = max(0.0f, gateWait - dt);
  for (int i = 0; i < MAX_FISH; i++) {
    pumpSend();
    Fish &f = fishes[i];
    if (!f.active) { unfedT[i] = 0.0f; continue; }
    if (!f.corpse) sinkT[i] = -1.0f;
    // 相位繞回，避免連續運作幾天後 float 精度不足、尾巴動作變卡（取所有倍率的公共週期，不會跳動）
    if (f.tailPhase > 125.66371f) f.tailPhase -= 125.66371f; // 20 圈
    if (f.phase     > 395.84067f) f.phase     -= 395.84067f; // 63 圈

    if (f.corpse) {
      updateFishCorpse(f, dt);
      continue;
    }
    if (f.species == SP_DRAGON && dgAct != DA_NONE && dgActStale) releaseDragonAct(f);           // 上一張畫面在做別的事（追飼料、睡覺…）

    if (f.dying) {
      if (f.species == SP_DRAGON) { updateDragonDeath(f, dt, t); continue; }
      if (isLimitedSpecies(f.species)) { updateFarewellFish(f, dt, step); continue; }
      startSink(f, t); continue;
    }

    f.age += gSlowDt; unfedT[i] += gSlowDt;
    if (unfedT[i] >= STARVE_SEC + i * 45.0f && canSink(f, i)) { startSink(f, t); continue; }      // 太久沒餵；一條一條來，不會全部同時
    if (fishBirth[i] > 0.0f) {
      float was = fishBirth[i];
      fishBirth[i] = max(0.0f, was - dt);
      if (was > 0.45f && fishBirth[i] <= 0.45f) spawnHeart(f.x, f.y - 14.0f);              // 快長好時才冒愛心
    }
    if ((isLimitedSpecies(f.species) || f.species == SP_DRAGON) && f.age >= f.maxAge) f.fullness += (92.0f - f.fullness) * min(1.0f, 0.5f * dt);      // 老了在等主人送別的不會再餓
    else f.fullness = max(0.0f, f.fullness - DIGEST_PER_SEC * dt);
    if (f.mateCooldown > 0.0f) f.mateCooldown = max(0.0f, f.mateCooldown - gSlowDt);
    if (f.noSleep > 0.0f) f.noSleep = max(0.0f, f.noSleep - dt);
    if (f.angryTimer > 0.0f) {
      float prevAngry = f.angryTimer;
      f.angryTimer = max(0.0f, f.angryTimer - dt);
      if ((int)(prevAngry / 0.8f) != (int)(f.angryTimer / 0.8f) && f.angryTimer > 0.2f) {
        float sc = getFishScale(f);
        int dir = (f.turnScale >= 0.0f) ? 1 : -1;
        spawnAngryMark(f.x + dir * (11.0f * sc), f.y - (13.0f * sc));
      }
    }

    if (isRareSpecies(f.species) && !f.sleeping) {
      float s = getFishScale(f);
      float underY = f.y + 15.0f * s;
      if (f.species == SP_SAKURA && chance(18)) {
        RGB c = (random(0, 2) == 0) ? RGB{255, 152, 212} : RGB{255, 232, 248};
        spawnSparkleVel(f.x - (f.vx >= 0 ? 18 : -18), f.y + random(-7, 8), 0.0f, -0.22f, c, 2, 22.0f, false);
      } else if (f.species == SP_BETTA && chance(13)) {
        if (random(0, 2) == 0) spawnWispyCloud(f.x + random(-9, 10), underY, -f.vx * 0.10f, -0.38f, {180, 88, 145}, {238, 152, 205}, {255, 226, 242}, 36.0f);
        else                   spawnWispyCloud(f.x + random(-9, 10), underY, -f.vx * 0.10f, -0.38f, {68, 138, 208}, {125, 205, 248}, {225, 246, 255}, 36.0f);
      } else if (f.species == SP_ICE) {
        if (chance(11)) spawnWispyCloud(f.x + random(-10, 11), underY, -f.vx * 0.10f, -0.42f, {55, 140, 215}, {138, 215, 248}, {228, 248, 255}, 40.0f);
        if (chance(14)) spawnSparkleVel(f.x + random(-15, 16), f.y + random(-8, 10), random(-4, 5) * 0.05f, -0.26f, {175, 238, 255}, 3, 28.0f, true);
      }
    }

    if (f.age >= f.maxAge) {
      if (f.species == SP_DRAGON) {
        f.age = f.maxAge; // 神龍壽命已滿先不飛昇，等主人餵魚後才啟動告別演出，避免錯過
        if (dragonFarewellDelay >= 0.0f && !dgInRift() && dgAct != DA_GALAXY && dgAct != DA_HOLE && dgAct != DA_GATE) {      // 正在穿裂縫、打外星人、吃黑洞，就等牠做完
          dragonFarewellDelay -= dt;
          if (dragonFarewellDelay <= 0.0f) {
            dragonFarewellDelay = -1.0f;
            f.dying = true; f.sleeping = false; f.dyingProgress = 0.0f;
            continue;
          }
        }
      } else if (isLimitedSpecies(f.species)) {
        f.age = f.maxAge;   // 限定魚也先等著，主人餵魚後才開始告別
        const uint32_t bit = 1UL << (&f - fishes); if (farewellGo & bit) { farewellGo &= ~bit; startFarewell(f); continue; }
      } else {
        f.age = f.maxAge; if (canSink(f, i)) { startSink(f, t); continue; }
      }
    }

    oldHint(f, i, dt);
    if (i == gagS[0].i || i == gagS[1].i) { gagN = i == gagS[0].i ? 0 : 1; gagFish(f, step); gagN = 0; continue; }
    if (holdFrozen(f, i, dt, step) || holdHit(f, i, dt, step) || steerLimited(f, i, dt, step)) continue;
    if (gateSteer(f, i, dt, step)) continue;
    if (dragonMourn(f, i, step, t) || galHide(f, i, step, t)) {
      f.noSleep = max(f.noSleep, NOSLEEP_ACTIVE_SEC);
      float wantDir = (f.targetVx >= 0.0f) ? 1.0f : -1.0f;
      if (f.turnScale < wantDir) f.turnScale = min(wantDir, f.turnScale + 3.6f * dt);
      else if (f.turnScale > wantDir) f.turnScale = max(wantDir, f.turnScale - 3.6f * dt);
      continue;
    }
    if (mating.active && (i == mating.maleIdx || i == mating.femaleIdx)) {
      float wantDir = (f.targetVx >= 0.0f) ? 1.0f : -1.0f;
      if (f.turnScale < wantDir) f.turnScale = min(wantDir, f.turnScale + 3.8f * dt);
      else if (f.turnScale > wantDir) f.turnScale = max(wantDir, f.turnScale - 3.8f * dt);
      continue;
    }

    if (nyeFishCelebrate(f, i, dt, step, t)) { f.noSleep = max(f.noSleep, NOSLEEP_ACTIVE_SEC); continue; }

    int stage = getLifeStage(f); if (stage == 4 && goesHome(f)) stage = 3;      // 限定魚和龍不會變老、不會游慢
    float s = getFishScale(f), hungryT = getHungryT(f);

    int  targetIdx  = -1;
    bool keepFacing = false, acting = false;
    if (f.fullness < FULL_THRESHOLD && f.angryTimer <= 0.0f && !(f.species == SP_DRAGON && dgAct == DA_BLINK)) {
      float bestDist = 999999.0f;
      for (int j = 0; j < MAX_FOOD; j++) {
        if (!foods[j].active || !foods[j].enteredWater) continue;
        float dx = foods[j].x - f.x, dy = foods[j].y - f.y;
        float d2 = dx * dx + dy * dy;
        if (d2 < bestDist) { bestDist = d2; targetIdx = j; }
      }
    }

    if (targetIdx >= 0 || f.angryTimer > 0.0f || f.noSleep > 0.0f) nodOn &= ~(1 << i);
    if (targetIdx >= 0) restOn &= ~(1 << i);
    if (f.sleeping && targetIdx < 0) nodT[i] = 1.0f; else if (!(nodOn >> i & 1)) {
      const float was = 1.0f - nodT[i]; nodT[i] = max(0.0f, nodT[i] - dt / (f.species == SP_DRAGON && napOut ? (targetIdx >= 0 ? 3.0f : 6.0f) : 1.8f));
      if (f.species == SP_DRAGON && napOut && was < 1.0f) {      // 起床：往前游，把身體從圈子裡帶出來；完全出來才去吃東西
        const float now = 1.0f - nodT[i]; f.x = constrain(f.x + (f.turnScale >= 0.0f ? 1.0f : -1.0f) * napD * (now * now - was * was), (float)(VIEW_X0 + 12), (float)(VIEW_X1 - 12));
        f.sleeping = false; f.noSleep = max(f.noSleep, 3.0f); targetIdx = -1;
      }
    }
    if (f.species == SP_DRAGON) { if (f.sleeping && nodT[i] >= 1.0f) napOut = true; else if (nodT[i] <= 0.0f) napOut = false; }
    if (f.species == SP_DRAGON && nodT[i] > 0.0f) { dgActWait = max(dgActWait, 1.0f); f.targetVx = fabsf(f.targetVx) * (f.turnScale >= 0.0f ? 1.0f : -1.0f); }      // 身體還沒展開，先不做動作、不轉身
    restK[i] = (restOn >> i & 1) ? min(1.0f, restK[i] + dt / 1.6f) : max(0.0f, restK[i] - dt / 1.6f);
    if (targetIdx >= 0) {
      f.sleeping = false;
      float speedMult = (stage == 4) ? 0.58f : (1.0f - hungryT * 0.25f);
      float dx = foods[targetIdx].x - f.x, dy = foods[targetIdx].y - f.y, dist = sqrtf(dx * dx + dy * dy);
      if (dist < max(12.0f, 18.0f * s)) {
        foods[targetIdx].active = false; foodCrumbs(foods[targetIdx]);
        f.fullness = min(100.0f, f.fullness + FOOD_FULLNESS_GAIN);
        f.noSleep  = max(f.noSleep, NOSLEEP_ACTIVE_SEC);
        spawnHeart(f.x, f.y - 16);
        if (f.species == SP_DRAGON) dgActWait = min(dgActWait, 1.2f);                            // 吃飽了開心，馬上表演一個
        if (stage <= 2)      f.age = min(f.maxAge * 0.40f, f.age + FEED_AGE_BOOST);
        else if (stage == 3) f.mateCooldown = max(0.0f, f.mateCooldown - FEED_MATE_BOOST);
        dirtyNeedSave = true;
      } else {
        float chaseSpeed = 1.65f * speedMult;
        f.targetVx = (dx / dist) * chaseSpeed;
        keepFacing = (fabsf(dx) < 10.0f);                 // 食物在正上／正下方時維持原本朝向，不左右抖動
        if (keepFacing || f.species == SP_DRAGON) f.vx += (f.targetVx - f.vx) * min(1.0f, 0.14f * step);
        else swimAlongSpine(f, 0.14f, step);
        f.x += f.vx * step;
        f.vy += ((dy / dist) * chaseSpeed - f.vy) * min(1.0f, 0.16f * step);
        f.y = max(WATER_SURFACE_Y + 18.0f, f.y + f.vy * step);
        f.baseY = constrain(f.y, WATER_SURFACE_Y + 24.0f, (float)(VIEW_Y1 - 48));
        f.depthGoal = f.baseY;
      }
      f.effort    += (1.0f - f.effort) * min(1.0f, 0.12f * step);
      f.tailPhase += 0.42f * speedMult * step;
    } else {
      if (isFishNightSleepTime(i, f) && f.noSleep <= 0.0f && f.fullness >= HUNGRY_THRESHOLD) {
        if (!f.sleeping && dozeOff(i, dt)) {
          f.sleeping = true;
          f.zzzCooldown = 0.8f + (random(0, 10) * 0.1f);
        } else if (!f.sleeping && sleepGap <= 0.0f) seekBed(i, dt);
        f.sleepTimer = 0.0f; // 天亮或跨年秀開始時立刻醒來
      } else {
        f.sleepTimer -= dt;
        if (f.sleepTimer <= 0.0f) {
          if (!f.sleeping) {
            if (countAwakeFish() > 1 && f.noSleep <= 0.0f && f.fullness >= HUNGRY_THRESHOLD && ((nodOn >> i & 1) || canSleepHere(i))) {
              if (dozeOff(i, dt)) {
                f.sleeping = true;
                f.sleepTimer = SLEEP_MIN_SEC + (random(0, 100) / 100.0f) * (SLEEP_MAX_SEC - SLEEP_MIN_SEC);
                f.zzzCooldown = 0.8f;
              } else f.sleepTimer = 0.0f;
            } else f.sleepTimer = 4.0f + random(0, 5);
          } else {
            f.sleeping = false;
            f.sleepTimer = AWAKE_MIN_SEC + (random(0, 100) / 100.0f) * (AWAKE_MAX_SEC - AWAKE_MIN_SEC);
          }
        }
      }

      if (f.sleeping) {
        restOn &= ~(1 << i); f.phase += 0.018f * step; f.tailPhase += 0.045f * step;      // 睡著了魚鰭還是慢慢擺
        f.effort -= f.effort * min(1.0f, 0.04f * step);
        float targetY = max(WATER_SURFACE_Y + 22.0f, f.baseY + ((f.species == SP_DRAGON) ? 0.0f : fastSin(f.phase) * 2.0f));   // 神龍睡著時靜止
        f.y += (targetY - f.y) * min(1.0f, 0.08f * step);
        f.zzzCooldown -= dt;
        if (f.zzzCooldown <= 0.0f) {
          int dir = (f.turnScale >= 0.0f) ? 1 : -1;
          spawnZzz(f.x + dir * (14.0f * s), f.y - (15.0f * s), random(0, 2));
          f.zzzCooldown = 1.15f;
        }
      } else if (f.angryTimer > 0.0f) {                    // 被吵醒：停在原地發脾氣，尾巴甩得很急、身體一頓一頓，氣消了才游走
        f.vx = 0.0f;                                       // 氣消後從靜止慢慢加速
        f.effort    += (0.8f - f.effort) * min(1.0f, 0.15f * step);
        f.tailPhase += 0.40f * step;
        f.depthGoal  = f.baseY;
        float huff   = max(0.0f, fastSin(f.angryTimer * 9.0f)) * ((f.species == SP_DRAGON) ? 0.0f : 1.8f);   // 神龍停著生氣時不動
        f.y += (max(WATER_SURFACE_Y + 18.0f, f.baseY - huff) - f.y) * min(1.0f, 0.30f * step);
      } else if (f.species == SP_DRAGON && !(nodOn >> i & 1) && updateDragonAct(f, dt, step, t)) {
        acting = true;
        dgActFrame = dgFrameNo;
      } else {
        float speedMult = ((stage == 4) ? 0.55f : (1.0f - hungryT * 0.55f)) * (1.0f - 0.92f * yawnOpen(i));
        // 擺幾下尾巴衝一段、再收起來滑行一段；每條魚節奏不同（倍率都是 1/63 的倍數，相位繞回時不會跳）
        float beat    = f.phase * 0.6666667f + i * 1.9f;
        float pace    = 0.86f + 0.24f * fastSin(beat) + 0.12f * fastSin(f.phase * 0.2857143f + i * 2.7f);
        float wantEff = 0.5f + 0.5f * fastSin(beat + 1.1f);              // 先出力，速度才跟著上來
        bool  turning = (fabsf(f.turnScale) < 0.92f);
        if (turning) wantEff = 1.0f;
        restNow(f, i, dt, turning);
        const float calm = max(nodT[i], restK[i] * (2.0f - restK[i]) * 0.97f), go = (1.0f - calm) * (1.0f - calm);      // 想睡或休息時慢下來
        wantEff *= 1.0f - 0.85f * calm;
        f.effort += (wantEff - f.effort) * min(1.0f, 0.06f * step);

        if (f.species == SP_DRAGON) f.vx += (f.targetVx - f.vx) * min(1.0f, 0.065f * step);
        else swimAlongSpine(f, 0.065f, step);
        if (!(nodOn >> i & 1)) nodV[i] = f.vx * speedMult * pace * go;
        f.x  += ((nodOn >> i & 1) ? nodV[i] * nodGo(f, nodT[i]) : f.species == SP_DRAGON && napOut ? 0.0f : f.vx * speedMult * pace * go) * step;
        f.x   = constrain(f.x, (float)(VIEW_X0 + 12), (float)(VIEW_X1 - 12));
        f.phase     += f.bobSpeed * speedMult * (1.0f - 0.5f * calm) * step;
        f.tailPhase += ((0.12f + 0.17f * f.effort + fabsf(f.vx) * 0.06f) * speedMult * (1.0f - calm) + 0.055f * calm) * step;

        // 偶爾換個深度，斜斜地游過去；偶爾在半路就想回頭
        fleeShark(f, i, dt);
        if (calm > 0.05f) f.depthGoal += (f.baseY - f.depthGoal) * min(1.0f, 0.1f * step);
        else if (f.species != SP_DRAGON) roamFish(f, dt);
        else if (bedT[i] <= 0.0f && chance(230)) f.depthGoal = pickDepth(f, 52);
        if (calm <= 0.05f && !turning && chance(1000) && f.x > VIEW_X0 + 70 && f.x < VIEW_X1 - 70) f.targetVx = -f.targetVx;
        float climb = (f.species == SP_DRAGON) ? 0.34f : f.climb;
        f.baseY += constrain((f.depthGoal - f.baseY) * 0.03f, -climb, climb) * step;
        float targetY = max(WATER_SURFACE_Y + 18.0f, f.baseY + fastSin(f.phase) * f.bobAmp * 0.6f * (f.species == SP_DRAGON ? 1.0f - calm : 1.0f));      // 神龍停下來時，頭不自己上下浮
        f.y += (targetY - f.y) * min(1.0f, 0.06f * step);

        int margin = max(20, (int)(30 * s)) + 16;          // 轉彎時還會往前游一小段，早一點開始轉
        if (f.species == SP_DRAGON) margin = 48;
        if (f.x > VIEW_X1 - margin && f.targetVx > 0.0f) {
          f.targetVx = -(0.62f + random(0, 6) * 0.09f);
          if (f.species == SP_DRAGON) f.depthGoal = pickDepth(f, 30);
        } else if (f.x < VIEW_X0 + margin && f.targetVx < 0.0f) {
          f.targetVx = (0.62f + random(0, 6) * 0.09f);
          if (f.species == SP_DRAGON) f.depthGoal = pickDepth(f, 30);
        }
      }
    }

    if (LimFx *L = limOf(i)) if (L->a > 0.0f && targetIdx < 0) f.targetVx = L->dir * (f.species == SP_SKYLAMP ? 0.001f : f.species == SP_KOI || f.species == SP_RABBIT || f.species == SP_SKELETON || f.species == SP_EGGFISH || f.species == SP_DRAGONBOAT ? 0.12f : 0.30f);              // 表演時慢慢滑行，不轉身
    // 3D 轉身側身平滑過渡 (-1.0 <-> +1.0)
    if (!f.sleeping && !acting) {
      float wantDir  = ((keepFacing || (nodOn >> i & 1) || (f.species == SP_DRAGON && nodT[i] > 0.0f) ? f.turnScale : f.targetVx) >= 0.0f) ? 1.0f : -1.0f;
      float turnRate = (f.species == SP_DRAGON ? 1.5f : (targetIdx >= 0 ? 4.8f : 3.6f)) * dt; // 神龍身體長，繞大圈慢慢轉
      if (f.turnScale < wantDir)      f.turnScale = min(wantDir, f.turnScale + turnRate);
      else if (f.turnScale > wantDir) f.turnScale = max(wantDir, f.turnScale - turnRate);
    }
  }

  updateSwimPose(step);

  if (countTotalPopulation() == 0) {
    if (emptySinceMs == 0) emptySinceMs = millis();
    // 魚全部離開了：等螃蟹把屍體都搬完、手上沒事，再回石洞拿兩顆新的蛋出來
    bool bodyLeft = corpseCrab.active;
    for (int i = 0; i < MAX_FISH; i++) if (fishes[i].active) bodyLeft = true;
    bool atHome = (crab.mode >= CRAB_GO_HOME && crab.mode <= CRAB_LEAVE_HOME && crab.mode != CRAB_STARTLED);
    if (!eggTap && millis() - emptySinceMs >= 4000UL && !bodyLeft && crab.active && !crab.dying && (crab.mode < CRAB_SEEK_FISH || atHome)) {
      crab.mode = atHome ? CRAB_FIND_EGGS : CRAB_FETCH_EGGS;               // 本來就在家，直接走到洞口掏蛋
      crab.targetBlade = -1; emptySinceMs = 0;
    }
  } else emptySinceMs = 0;

  for (int i = 0; i < MAX_HEARTS; i++)   if (hearts[i].active)   { hearts[i].y += hearts[i].vy * step; hearts[i].life -= step; if (hearts[i].life <= 0) hearts[i].active = false; }
  for (int i = 0; i < MAX_SPARKLES; i++) if (sparkles[i].active) { sparkles[i].x += sparkles[i].vx * step; sparkles[i].y += sparkles[i].vy * step; sparkles[i].life -= step; if (sparkles[i].life <= 0) sparkles[i].active = false; }
  for (int i = 0; i < MAX_CLOUDS; i++)   if (clouds[i].active)   { clouds[i].x += clouds[i].vx * step; clouds[i].y += clouds[i].vy * step; clouds[i].life -= step; if (clouds[i].life <= 0 || clouds[i].y < WATER_SURFACE_Y + 6) clouds[i].active = false; }
  for (int i = 0; i < MAX_ZZZ; i++)      if (zzzs[i].active)       { zzzs[i].x += zzzs[i].vx * step; zzzs[i].y += zzzs[i].vy * step; zzzs[i].life -= step; if (zzzs[i].life <= 0 || zzzs[i].y < WATER_SURFACE_Y + 4) zzzs[i].active = false; }
  for (int i = 0; i < MAX_ANGRY; i++)    if (angryMarks[i].active) { angryMarks[i].y += angryMarks[i].vy * step; angryMarks[i].life -= step; if (angryMarks[i].life <= 0.0f) angryMarks[i].active = false; }
  for (int i = 0; i < MAX_TRIMLEAF; i++) if (trimLeaves[i].active){ trimLeaves[i].x += (trimLeaves[i].vx + fastSin(t * 4.0f + i) * 0.15f) * step; trimLeaves[i].y += trimLeaves[i].vy * step; trimLeaves[i].life -= step; if (trimLeaves[i].life <= 0 || trimLeaves[i].y < WATER_SURFACE_Y + 4) trimLeaves[i].active = false; }
  for (int i = 0; i < NUM_BUBBLES; i++) {
    bubbles[i].y -= bubbles[i].speed * step;
    if (bubbles[i].y <= getWaveY(bubbles[i].x, t) + 1.0f) {
      if (bubbles[i].radius >= 3.0f) spawnRipple(bubbles[i].x, 9.0f);
      bubbles[i].y = VIEW_Y1 - random(4, 20); bubbles[i].x = random(VIEW_X0 + 16, VIEW_X1 - 16); bubbles[i].isSpirit = false;
    }
  }
  for (int i = 0; i < MAX_RIPPLES; i++) if (ripples[i].active) { ripples[i].radius += 18.0f * dt; if (ripples[i].radius >= ripples[i].maxRadius) ripples[i].active = false; }

  unsigned long now = millis();
  if ((now - lastSaveMs >= 300000UL) || (dirtyNeedSave && (now - lastSaveMs >= 30000UL))) saveProgress();
}

void setup() {
#if SHOW_PERF_LOG
  Serial.begin(115200);
#endif
  pinMode(BLK_PIN, OUTPUT);
  digitalWrite(BLK_PIN, HIGH);

  pinMode(BTN_PIN, INPUT_PULLUP);
  pinMode(TOUCH_GND, OUTPUT); digitalWrite(TOUCH_GND, LOW);
  pinMode(TOUCH_VCC, OUTPUT); digitalWrite(TOUCH_VCC, HIGH);
  pinMode(TOUCH_PIN, INPUT);

  initMathLUTs();

  tft.init();
  tft.setRotation(SCREEN_ROTATION);
  tft.fillScreen(TFT_BLACK);

  canvas.setColorDepth(16);
  canvas.setBuffer(canvasBuf, SCREEN_W, SCREEN_H, 16);

  randomSeed(esp_random());
  initEnvironment();                      // 連 WiFi 的畫面也用同一缸水草，進魚缸時接得上
  runBootWifiSync();
  presentFull = true;

  if (!loadProgress()) {
    spawnBabyCrab();
    if (!eggTap) beginEggDelivery();                      // 重置後還沒點過就斷電：繼續等
    saveProgress();
  }

  btnWasDown   = isInputDown();
  lastUpdateMs = millis();
  lastSaveMs   = millis();
}

void logPerf(unsigned long frameStartMs) {
#if SHOW_PERF_LOG
  static uint32_t frames = 0, busyMs = 0, sinceMs = 0;
  uint32_t nowMs = millis();
  frames++;
  busyMs += nowMs - frameStartMs;
  if (nowMs - sinceMs >= 2000UL) {
    Serial.printf("FPS %.1f | busy %.1f ms/frame | sent %.0f%% | heap %u\n",
                  frames * 1000.0f / (nowMs - sinceMs), (float)busyMs / frames,
                  perfTilesSent * 100.0f / (frames * TILE_ROWS * TILE_COLS), (unsigned)ESP.getFreeHeap());
    frames = 0; busyMs = 0; perfTilesSent = 0; sinceMs = nowMs;
  }
#else
  (void)frameStartMs;
#endif
}

void loop() {
  // 影格上限：提早畫完就讓出 CPU
  static unsigned long frameStartMs = 0;
  presentStep(false);
  while (millis() - frameStartMs < FRAME_MIN_MS) { presentStep(false); delay(1); }
  frameStartMs = millis();
  handleButton();
  updateWifiRetry();

  unsigned long now = millis();
  float dt = min(0.08f, (now - lastUpdateMs) * 0.001f);
  lastUpdateMs = now;
  gFrameScale = dt * REF_FPS;
  // 動畫時間每 6283.185 秒（2π x 1000）繞回一次：sin 剛好接得上，連續開機多天也不會因精度變卡
  float t = (now % 6283185UL) * 0.001f;

  if (stepWipe(dt)) { presentStep(true); applyWipeAction(); }
  presentStep(false); updateEcosystem(dt, t);
  presentStep(true);                                      // 上一張全部送出去了才能清掉
  canvas.clearClipRect();
  memset(canvasBuf, 0, sizeof(canvasBuf));
  canvas.setClipRect(VIEW_X0, VIEW_Y0, VIEW_W, VIEW_H);

  if (!bdayCover()) {
    drawCleanWaterSurface(t);
    pumpSend();
    drawCrabHome(t);
    if (bdayParty()) drawBdayTable(t);
    pumpSend();
    for (int i = 0; i < MAX_EGGS; i++)   if (i != swapEgg && !(isCrabIndoor() && isEggHeld(i))) drawEgg(eggs[i], t);
    drawHatchShells(false);
    for (int i = 0; i < MAX_FOOD; i++)   drawFood(foods[i], t);
    drawTrimLeaves();
    drawWispyClouds();

    for (int i = 0; i < NUM_BLADES; i++) if (blades[i].isBackLayer) drawGrassBlade(blades[i], t);
    drawPixelJellyfish(tankJelly.x, tankJelly.y, tankJelly.pulsePhase, tankJelly.drift, t);
    drawJellyExtras(t);
    for (int i = 0; i < MAX_FISH; i++) { pumpSend(); drawTankFish(i, t); }
    if (sharkOn) drawUnifiedPixelFish(shark, t);
    drawHatchShells(true);
    drawPixelCrab();
    for (int i = 0; i < NUM_BLADES; i++) if (!blades[i].isBackLayer) drawGrassBlade(blades[i], t);
    for (int i = 0; i < MAX_SPARKLES; i++) drawSparkle(sparkles[i]);

    drawZzzs();
    drawAngryMarks(t);
    drawEggSwap(t);
    for (int i = 0; i < MAX_HEARTS; i++)  drawHeart(hearts[i]);
    for (int i = 0; i < NUM_BUBBLES; i++) drawBubble(bubbles[i], t);
    if (bdayParty()) { drawBdayConfetti(30, t); drawBdayTitle(BD_CX, VIEW_Y0 + 16, t); }
  }

  updateAndDrawNewYearShow(dt, t);
  drawBdayGift(dt, t);
  drawWipe(t);
  drawTestBadge();
  presentStart();
  logPerf(frameStartMs);
}
