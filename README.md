# Fish_Tank

繁體中文 | [English](README.en.md)

用 ESP32-C3 和 240×240 的 ST7789 小螢幕做的像素電子魚缸。魚會自己游泳、睡覺、交配、產卵、變老，斷電後也會記住魚缸的狀態。

目前收錄的是 `fish_v3`：為 24.5mm 透鏡校準過顯示範圍的版本。

> **測試狀態**：這個版本已編譯成功，並在電腦上模擬測試過，但這個公開版本身還沒有燒錄到板子（作者的 v3 板子跑的是同一套魚缸程式，只有長按後的畫面和生日派對不同）。速度是在另一塊執行同一套魚缸程式的 ESP32-C3 板子上量的，共 57 種情況的速度（每秒張數，取平均）：平常 5 條魚約 38 張，星空龍加滿 6 條魚約 35 張，各種吐息約 29～37 張，黑洞約 28 張，銀河大戰約 27 張，換蛋約 30 張，蛋裂開孵化約 40 張，跨年煙花約 26 張。加入魚躍龍門、雪球和變金色的那一版另外重量了 5 種 6 條魚的情況：平常約 31 張，魚躍龍門約 28 張，3 條魚同時變金約 28 張，季節魚做動作約 31 張，變金的季節魚做動作約 29 張；加入睡覺和休息的那一版量了 6 條魚的情況：平常約 30 張，休息約 31 張，全部睡著約 31 張，神龍起床約 31 張，4 條發光等告別約 27 張。最新版讓神龍白天不再停下來休息，還沒有重新量。其他數字是較早的版本量的。這些都是平均值，最忙的瞬間會短暫低於 25 張。小睡頻率、無線更新的分割區檢查，以及限定魚在各節日和季節的出現時間，只在電腦上編譯和模擬過，還沒有在實機上驗證。

<p align="center"><img src="images/scene_tank.gif" alt="魚缸畫面" width="438"></p>

> 這一頁的圖片和動畫都是用 `fish_v3.ino` 的繪圖程式在電腦上模擬產生的，不是實機照片；有些場景為了展示而安排了特定的魚；魚、龍、蛋、螃蟹和水母的展示圖做成了循環播放，節奏和實際略有不同。

## 目錄

[魚的種類](#魚的種類) · [限定魚](#限定魚) · [鯊魚嘉賓](#鯊魚嘉賓) · [蛋](#蛋) · [互動](#互動) · [螃蟹](#螃蟹) · [水母](#水母) · [特效](#特效) · [節日裝飾](#節日裝飾) · [生日驚喜](#生日驚喜) · [連接 WiFi](#連接-wifi) · [Update 無線更新](#update-無線更新) · [操作方式](#操作方式) · [硬體與接線](#硬體與接線) · [編譯與燒錄](#編譯與燒錄)

## 魚的種類

普通魚、神龍和季節魚加上蛋，最多 5 條，而且每條品種都不同；節日魚另外多 1 條的位子。一般的魚壽命約 5～7 天。

### 餓了、老了、準備離開

| 餓了：變淺，最後沉底 | 普通魚老了：打哈欠 | 龍和限定魚準備離開：發光 |
|---|---|---|
| <img src="images/life_hungry.gif" alt="餓了變淺，最後沉底" width="260"> | <img src="images/life_old.gif" alt="老了打哈欠吐泡泡" width="260"> | <img src="images/life_leaving.gif" alt="準備離開時身體發光" width="260"> |

- **餓了**：幾個小時沒餵，魚的顏色就會慢慢變淺，吃飽了會變回來。**連續一天半（36 小時）沒餵就會死**，每一種魚都一樣，包括神龍和限定魚。關機的時間不算。
- **死掉**：不管是餓死還是老死，都會慢慢沉到缸底，再由螃蟹拖走。
- **普通魚老了**：游得比較慢，偶爾停下來瞇眼打哈欠，吐一顆大泡泡。
- **神龍和限定魚的時間到了**：牠們不會變老，而是身體周圍發出暖黃色的光，慢慢一亮一暗，等你送牠離開。這時短按一下就會開始告別，一次送一條；**這一下不會撒飼料，也不算餵食**，要餵其他魚就再按一次。

**前後深度**：每條魚（包括神龍）會隨機游在前面或後面，過一陣子慢慢換位置，所以不會老是同一條被擋住。只有兩條魚沒有重疊時才會交換，不會突然跳到前面。要做招牌動作的魚會先換到最前面，被擋住時就先游到空的地方再開始。

**轉身**：每次隨機往前轉（看得到臉）或往後轉（看得到魚背，尾巴從前面甩過去），帽子和花紋也會跟著轉。神龍有自己的轉彎方式。

<img src="images/turn_back.gif" alt="上排往前轉，下排往後轉" width="520">

上排是往前轉，下排是往後轉。

| 外觀 | 名稱 | 稀有度 | 特效 |
|---|---|---|---|
| <img src="images/fish_clownfish.gif" alt="小丑魚" width="260"> | 小丑魚 | 普通 | — |
| <img src="images/fish_neon_tetra.gif" alt="霓虹燈魚" width="260"> | 霓虹燈魚 | 普通 | — |
| <img src="images/fish_butterflyfish.gif" alt="蝴蝶魚" width="260"> | 蝴蝶魚 | 普通 | — |
| <img src="images/fish_sakura_betta.gif" alt="櫻花半月鬥魚" width="260"> | 櫻花半月鬥魚 | ★ | 一圈粉色星環、粉色星光 |
| <img src="images/fish_siamese_betta.gif" alt="泰國鬥魚" width="260"> | 泰國鬥魚 | ★★ | 粉藍星環、粉色和藍色的飄雲 |

### 神龍（★★★★★）

最稀有的物種，同時最多一條，壽命約 7～9 天。有五種，吐息都不一樣，身邊會跟著一顆龍珠。金、白、紅、藍四種有閃電環繞；最稀有的是**星空龍**，身上有星星一閃一閃，還有三顆彗星繞著牠飛，平均每 20 顆龍蛋才有 1 顆。

| 金龍 | 白龍 |
|---|---|
| <img src="images/dragon_gold.gif" alt="金龍" width="340"> | <img src="images/dragon_white.gif" alt="白龍" width="340"> |
| **紅龍** | **藍龍** |
| <img src="images/dragon_red.gif" alt="紅龍" width="340"> | <img src="images/dragon_blue.gif" alt="藍龍" width="340"> |
| **星空龍（最稀有）** |  |
| <img src="images/dragon_star.gif" alt="星空龍" width="340"> |  |

### 限定魚

限定魚要先[連接 WiFi](#連接-wifi) 對時才會出現，而且不戴一般的節日頭飾。圖片裡中間那一下就是牠的招牌動作。

#### 節日魚

節日前 3 天到後 2 天出現，一次一條，佔額外的 1 個名額。不用交配：節日期間，只要這個節日還沒拿過，螃蟹就會從石洞裡拿出牠的蛋；每個節日拿一次，斷電也記得。新年和聖誕節各有兩種，隨機出一種。

| 外觀 | 蛋 | 名稱 | 出現時間 | 特效 | 招牌動作 |
|---|---|---|---|---|---|
| <img src="images/limited_skeleton.gif" alt="骷髏魚" width="260"> | <img src="images/egg_skeleton.gif" alt="骷髏魚" width="84"> | 骷髏魚 | 萬聖節（10/31） | 綠光和圍著身體的死神綠霧 | 骨頭一節節散開，再接回來 |
| <img src="images/limited_fortune.gif" alt="財神魚" width="260"> | <img src="images/egg_fortune.gif" alt="財神魚" width="84"> | 財神魚 | 元旦、農曆新年 | 身邊一直冒出金幣 | 轉圈灑金幣 |
| <img src="images/limited_nian.gif" alt="年獸魚" width="260"> | <img src="images/egg_nian.gif" alt="年獸魚" width="84"> | 年獸魚 | 元旦、農曆新年 | 紅紙屑和紅包 | 大吼一聲，震飛紅紙屑和紅包 |
| <img src="images/limited_skylamp.gif" alt="孔明燈魚" width="260"> | <img src="images/egg_skylamp.gif" alt="孔明燈魚" width="84"> | 孔明燈魚 | 元宵節 | 燈火忽明忽暗，遠處飄著小天燈 | 放天燈許願：浮出「福」字，小天燈一盞盞升空，散成星光 |
| <img src="images/limited_eggfish.gif" alt="彩蛋魚" width="260"> | <img src="images/egg_eggfish.gif" alt="彩蛋魚" width="84"> | 彩蛋魚 | 復活節 | 彩色紙屑和小彩蛋 | 把自己的蛋身打開，探出一隻小雞，蹦出糖果和小彩蛋，再蓋回去 |
| <img src="images/limited_dragonboat.gif" alt="龍舟魚" width="260"> | <img src="images/egg_dragonboat.gif" alt="龍舟魚" width="84"> | 龍舟魚 | 端午節 | 划水的水花 | 賽龍舟：跟著鼓點越划越快，衝出去搶下一面錦旗 |
| <img src="images/limited_rabbit.gif" alt="玉兔魚" width="260"> | <img src="images/egg_rabbit.gif" alt="玉兔魚" width="84"> | 玉兔魚 | 中秋節 | 背後一輪月亮和星星 | 月餅從月亮掉到嘴邊，一口一口吃掉，吃完開心地跳一下 |
| <img src="images/limited_santa.gif" alt="聖誕老人魚" width="260"> | <img src="images/egg_santa.gif" alt="聖誕老人魚" width="84"> | 聖誕老人魚 | 聖誕節（12/25） | 飄落的禮物、雪花和金星星 | 跳起來撒禮物 |
| <img src="images/limited_ice.gif" alt="冰魚" width="260"> | <img src="images/egg_ice.gif" alt="冰魚" width="84"> | 冰魚 | 聖誕節（12/25） | 冰藍星環、雪花和寒雲 | 偶爾把前面的魚凍住，過一會兒才解凍 |

| 冰魚凍住前面的魚，過一會兒解凍 | 螃蟹拿出節日魚的蛋 |
|---|---|
| <img src="images/ice_freeze.gif" alt="冰魚凍住前面的魚" width="260"> | <img src="images/crab_holiday_egg.gif" alt="螃蟹拿出節日魚的蛋" width="260"> |

#### 季節魚

和普通魚一起算在 5 條裡，靠交配產下，只有當季才生得出來，一次一條。

| 外觀 | 蛋 | 名稱 | 出現時間 | 特效 | 招牌動作 |
|---|---|---|---|---|---|
| <img src="images/limited_koi.gif" alt="櫻花錦鯉" width="260"> | <img src="images/egg_koi.gif" alt="櫻花錦鯉" width="84"> | 櫻花錦鯉 | 春（3～5 月） | 飄落的花瓣 | 搖籤筒，籤跳出來落在牠面前，打開是「大吉」 |
| <img src="images/limited_firefly.gif" alt="螢火蟲魚" width="260"> | <img src="images/egg_firefly.gif" alt="螢火蟲魚" width="84"> | 螢火蟲魚 | 夏（6～8 月） | 尾巴一閃一閃，旁邊一群螢火蟲 | 發出大光，螢火蟲圍過來 |
| <img src="images/limited_maple.gif" alt="楓葉魚" width="260"> | <img src="images/egg_maple.gif" alt="楓葉魚" width="84"> | 楓葉魚 | 秋（9～11 月） | 尾巴是一片楓葉，身後飄著落葉 | 轉圈捲起一陣落葉 |
| <img src="images/limited_snow.gif" alt="雪花魚" width="260"> | <img src="images/egg_snow.gif" alt="雪花魚" width="84"> | 雪花魚 | 冬（12～2 月） | 身邊飄著雪花 | 捲起暴風雪、滾出一顆雪球，頂出去砸在地上，散成一大朵雪花 |

| 雪球砸中螃蟹，螃蟹被埋住再搖出來 |
|---|
| <img src="images/snow_crab.gif" alt="雪球砸中螃蟹，螃蟹被埋住再搖出來" width="260"> |

#### 限定魚的告別

限定魚老了不會像普通魚那樣沉下去，每一種都有自己的離開方式。時間到了，牠會先發著光留在缸裡等你，**短按一下才會開始告別**，一次送一條，從牠當時的位置離開。

| <img src="images/bye_skeleton.gif" alt="骷髏魚" width="219"><br>**骷髏魚**<br>死神用綠光大鐮刀劃開一道裂縫，牠游進去 | <img src="images/bye_fortune.gif" alt="財神魚" width="219"><br>**財神魚**<br>祥雲出現，載著牠飛上天 | <img src="images/bye_nian.gif" alt="年獸魚" width="219"><br>**年獸魚**<br>螃蟹丟鞭炮，把牠嚇跑 |
|:---:|:---:|:---:|
| <img src="images/bye_skylamp.gif" alt="孔明燈魚" width="219"><br>**孔明燈魚**<br>火越燒越旺，跟著小天燈飛上天 | <img src="images/bye_eggfish.gif" alt="彩蛋魚" width="219"><br>**彩蛋魚**<br>自己變成一顆彩蛋，蛋裂開飛出一群蝴蝶 | <img src="images/bye_dragonboat.gif" alt="龍舟魚" width="219"><br>**龍舟魚**<br>聽到鼓聲，跟一隊小龍舟衝過終點 |
| <img src="images/bye_rabbit.gif" alt="玉兔魚" width="219"><br>**玉兔魚**<br>嫦娥下來抱起牠飛進月亮，月亮上留下影子 | <img src="images/bye_santa.gif" alt="聖誕老人魚" width="219"><br>**聖誕老人魚**<br>馴鹿雪橇來接牠，一路撒禮物 | <img src="images/bye_ice.gif" alt="冰魚" width="219"><br>**冰魚**<br>結成一朵冰晶花，碎成雪花，留下一片極光 |
| <img src="images/bye_koi.gif" alt="櫻花錦鯉" width="219"><br>**櫻花錦鯉**<br>躍過鳥居，化成花瓣飛走 | <img src="images/bye_firefly.gif" alt="螢火蟲魚" width="219"><br>**螢火蟲魚**<br>化成一群螢火蟲，飛上去變成星星 | <img src="images/bye_maple.gif" alt="楓葉魚" width="219"><br>**楓葉魚**<br>變成一片大楓葉，隨風飄走 |
| <img src="images/bye_snow.gif" alt="雪花魚" width="219"><br>**雪花魚**<br>身體化成雪，裡面的帽子、鼻子和圍巾掉下去，由下往上堆成雪人，最後融成一灘水 |  |  |

### 鯊魚嘉賓

<p align="center"><img src="images/shark.gif" alt="鯊魚追著魚跑" width="330"></p>

不定時從畫面外游進來，追著魚跑，但不會吃牠們，追一陣子就離開。

## 蛋

蛋的顏色和孵出來的魚相同，看蛋就知道會是什麼魚，只有星空龍的蛋一開始會裝成普通的蛋。快孵化時，蛋會一步一步給提示，見[孵化過程](#孵化過程)。限定魚的蛋旁邊還有自己的特效，像骷髏魚的綠霧、財神魚的金幣、雪花魚的雪花。

| 蛋 | 會孵出 | 樣子 |
|---|---|---|
| <img src="images/egg_clownfish.gif" alt="小丑魚" width="66"> | 小丑魚 | 橘色 |
| <img src="images/egg_neon_tetra.gif" alt="霓虹燈魚" width="66"> | 霓虹燈魚 | 藍色 |
| <img src="images/egg_butterflyfish.gif" alt="蝴蝶魚" width="66"> | 蝴蝶魚 | 黃色 |
| <img src="images/egg_sakura_betta.gif" alt="櫻花半月鬥魚" width="66"> | 櫻花半月鬥魚 | 粉色，有光環和小星星 |
| <img src="images/egg_siamese_betta.gif" alt="泰國鬥魚" width="66"> | 泰國鬥魚 | 粉色帶藍，或藍色帶粉（這種魚有兩種配色），有光環和小星星 |
| <img src="images/egg_dragon_gold.gif" alt="金龍" width="66"> | 金龍 | 金色，兩顆小龍珠拖著光尾繞著蛋轉，偶爾有電弧 |
| <img src="images/egg_dragon_white.gif" alt="白龍" width="66"> | 白龍 | 白色，兩顆小龍珠拖著光尾繞著蛋轉，偶爾有電弧 |
| <img src="images/egg_dragon_red.gif" alt="紅龍" width="66"> | 紅龍 | 紅色，兩顆小龍珠拖著光尾繞著蛋轉，偶爾有電弧 |
| <img src="images/egg_dragon_blue.gif" alt="藍龍" width="66"> | 藍龍 | 藍色，兩顆小龍珠拖著光尾繞著蛋轉，偶爾有電弧 |
| <img src="images/egg_dragon_star.gif" alt="星空龍" width="116"> | 星空龍 | 一開始看起來是小丑魚、霓虹燈魚或蝴蝶魚的蛋，半小時後才被換成這顆：紫色，背後有一個旋轉的銀河，外面同樣有兩顆小龍珠 |

### 星空龍換蛋

<p align="center"><img src="images/star_egg_swap.gif" alt="龍的手從裂縫裡伸出來，把普通的蛋換成星空龍蛋" width="438"></p>

星空龍的蛋產下來時，會裝成三種普通魚其中一種的蛋。半小時後，蛋的旁邊出現一條細縫，一片小爪子從縫裡長出來，由上往下把它切開。接著龍的手從側面伸出來，拿走普通的蛋，換上背後有銀河的星空龍蛋。是不是星空龍，在交配時就已經決定了，換蛋不會改變機率。

### 孵化過程

| 小丑魚 | 冰魚 | 金龍 |
|---|---|---|
| <img src="images/hatch_clownfish.gif" alt="小丑魚" width="260"> | <img src="images/hatch_ice_fish.gif" alt="冰魚" width="260"> | <img src="images/hatch_dragon_gold.gif" alt="金龍" width="260"> |

蛋沉到水底後，看牠的樣子就知道還有多久孵化：

| 剩 30 分鐘 | 剩 20 分鐘 | 剩 10 分鐘 | 剩 5 分鐘 | 剩 1 分鐘 |
|---|---|---|---|---|
| <img src="images/egg_hint_1.gif" alt="看得到眼睛" width="96"> | <img src="images/egg_hint_2.gif" alt="偶爾抖一陣" width="96"> | <img src="images/egg_hint_3.gif" alt="抖了停、抖了停" width="96"> | <img src="images/egg_hint_4.gif" alt="蛋頂裂開一點" width="96"> | <img src="images/egg_hint_5.gif" alt="由上往下裂到一半" width="96"> |
| 看得到眼睛 | 偶爾抖一陣 | 抖了停、抖了停 | 蛋頂裂開一點 | 由上往下裂到一半 |

最後 2 秒裂痕一路裂到底，蛋殼分成左右兩半滾開，小魚從很小慢慢舒展開來，冒出愛心後游走。一開始那兩顆蛋孵得很快，提示時間會照比例縮短。上面的動畫是加速播放的，實際孵化時間如下：

| 蛋 | 孵化時間 |
|---|---|
| 一開始的兩顆 | 約 15 秒 |
| 交配產下的第一顆 | 1 小時 |
| 同一次產下的第二顆 | 1 小時 5 分鐘 |
| 星空龍 | 先裝成普通蛋半小時，換蛋後再照上面的時間孵化 |

- **一開始的兩顆蛋**：螃蟹會從石洞抱出一顆小丑魚蛋和一顆霓虹燈魚蛋。重置之後，要短按一下，牠才會去拿。魚缸裡的魚全部離開後，牠會再去拿兩顆新的。
- **長大**：小魚會一點一點長大，魚鰭從身體旁邊慢慢長齊，不會突然變大。
- **之後的蛋**：由一公一母的成魚交配產下，一次 1～2 顆。
- **稀有機率**：每顆蛋先有 3.5% 的機率是神龍（缸裡沒有神龍時），其中每 20 顆約有 1 顆是星空龍；不是神龍的話，有 28% 是有星級的魚，爸媽之中有星級的魚時提高到 55%。抽到缸裡已經有的品種會重抽，所以實際比例會隨缸裡的魚改變。

<p align="center"><img src="images/scene_start.gif" alt="螃蟹抱出兩顆蛋，然後孵化" width="330"></p>

## 互動

| 餵食 | 吵醒睡著的魚 | 共舞和產卵 |
|---|---|---|
| <img src="images/scene_feed.gif" alt="餵食" width="260"> | <img src="images/scene_sleep.gif" alt="吵醒睡著的魚" width="260"> | <img src="images/scene_mating.gif" alt="共舞和產卵" width="260"> |

- **餵食**：點一下撒下 3 顆彩色飼料，落水濺起水花，再邊晃邊沉；不夠飽的魚會游過來吃，吃到時飼料碎成小屑，頭上冒愛心。小魚吃了長得比較快，成魚吃了比較快能再交配。
- **吵醒**：餵食會吵醒睡著的魚，牠們會冒出生氣記號，過一陣子才睡回去。
- **共舞**：一對成魚會先會合，並排游泳、上下交換位置，再一起游到水底產卵。神龍不會繁殖。
- **睡覺**：白天約 50～75 分鐘小睡一次，每次 30～60 秒；對過時間後，晚上 10 點到早上 6 點也會睡，大約兩分鐘內一條接一條睡著，早上也是一條接一條醒來。睡前會先慢下來，太擠就再游一下找別的位置；睡著後魚鰭還會慢慢擺。神龍睡覺時頭先繞圈，身體跟著盤起來；起床時頭往前游，把身體從圈裡帶出來。
- **休息**：醒著的魚偶爾會停下來幾秒，魚鰭輕輕擺動，再慢慢游走。神龍例外：白天一直游，晚上才盤起來睡。

  <img src="images/dragon_sleep.gif" alt="神龍盤成一圈睡覺，再游出來起床" width="600">

### 神龍的動作

| 載螃蟹 | 追龍珠 | 躍出水面 |
|---|---|---|
| <img src="images/scene_ride.gif" alt="載螃蟹" width="260"> | <img src="images/scene_pearl.gif" alt="追龍珠" width="260"> | <img src="images/scene_leap.gif" alt="躍出水面" width="260"> |

| 飛昇告別 | 星空龍的裂縫告別 |
|---|---|
| <img src="images/scene_farewell.gif" alt="飛昇告別" width="260"> | <img src="images/rift_fish_skin.gif" alt="星空龍的裂縫告別" width="260"> |

| 魚躍龍門 | 變成金色的魚做動作 |
|---|---|
| <img src="images/scene_gate.gif" alt="魚躍龍門" width="260"> | <img src="images/gold_acts.gif" alt="變成金色的魚做動作" width="260"> |

- **魚躍龍門**：龍把龍珠丟到水底，變出一座龍門，龍珠停在屋頂上。龍對一條魚吐出金光，那條魚就躍過龍門，全身變成金色，頭上長出小龍角。之後龍珠回到龍的身邊，龍門沉下去。五種龍都會，兩次之間至少隔 45～75 分鐘，鯊魚在的時候不會出現。
- **金色**：維持約 20 秒，這時做招牌動作，連特效都是金色的，像金色的雪球和金色的籤筒。金色退掉時，小龍角也一起消失。

**吐息**：每種龍的屬性不同，吐出來的也不同。停止吐息後，已經噴出去的會順著慣性飛遠才消失。被噴到的魚會有不同的反應，但不會受傷，過幾秒就恢復：

| | | |
|---|---|---|
| <img src="images/breath_gold.gif" alt="金龍" width="219"><br>**金龍**<br>金色光束，光環一圈圈往前推；被照到的魚全身鍍上一層金 | <img src="images/breath_white.gif" alt="白龍" width="219"><br>**白龍**<br>冰霜和雪花；魚被凍在冰塊裡，過一會兒才解凍 | <img src="images/breath_red.gif" alt="紅龍" width="219"><br>**紅龍**<br>火焰；魚停在原地被燻得黑黑的，火停了就左右甩動身體，把灰抖掉 |
| <img src="images/breath_blue.gif" alt="藍龍" width="219"><br>**藍龍**<br>藍白色的雷電；魚被電得僵住，之後游一下又被殘留的電電一下，幾次後才恢復 | <img src="images/breath_star.gif" alt="星空龍" width="219"><br>**星空龍**<br>轉著圈噴出來的星星；魚轉著圈越縮越小、消失不見，過一會兒再從別的地方轉出來 |  |

- 牠會不時自己表演：翻筋斗、盤成一圈、追龍珠、躍出水面、吐息、變出龍門，或載著受驚的螃蟹游一圈再放下。剛吃飽時會很快表演一個。
- **飛昇告別**：神龍壽命到了不會馬上離開，會發著光等你短按一下，才盤起身體捲起一道龍捲風，乘著它飛昇。水面會被捲成漩渦，其他的魚也會被捲進去轉幾圈，風停了就繼續游。
- **星空龍的告別**：牠不走龍捲風，而是用龍爪由上往下劃開一道宇宙裂縫，整條游進去。旁邊的魚會好奇地跟進去，最多兩條，第一條剛進去，第二條就跟上。牠們被龍爪踢出來，翻幾圈、頭暈冒星星，裂縫才合起來。最後星星從那裡飛散出來，在水裡排成龍的星座，再慢慢散去。
- **星空外觀**：進過裂縫的魚，出來後全身變成星空的顏色，維持 1 小時，時間到了再慢慢變回原本的顏色。斷電重開會接著倒數。

| 星空外觀慢慢消失，變回原本的顏色 |
|---|
| <img src="images/star_fish_fade.gif" alt="星空外觀慢慢消失，變回原本的顏色" width="260"> |

**星空龍的專屬動作**

| 流星雨聚成黑洞 | 穿過裂縫，從另一邊出來 | 轉出銀河，和外星人打架 |
|---|---|---|
| <img src="images/star_hole.gif" alt="流星雨聚成黑洞" width="260"> | <img src="images/star_blink.gif" alt="穿過裂縫，從另一邊出來" width="260"> | <img src="images/star_galaxy_fight.gif" alt="轉出銀河，和外星人打架" width="260"> |

| 全息呼吸光 | 星座 | 分身 |
|---|---|---|
| <img src="images/star_holo.gif" alt="全息呼吸光" width="260"> | <img src="images/star_constellation.gif" alt="星座" width="260"> | <img src="images/star_split.gif" alt="分身" width="260"> |

- **全息呼吸光**：每隔幾秒，一段螢光青或紫紅色的光從龍頭慢慢流到龍尾，經過的鱗片漸漸變成發光線框，再漸漸變回來。
- **拖尾**：游動時尾巴後面灑下一路星辰，大大小小、一閃一閃，慢慢散開。
- **流星雨聚成黑洞**：流星一顆顆落在龍的身後，被牠帶著一圈圈旋轉、越轉越靠近中間，聚成光球再塌成黑洞。龍用前爪抱住它，一下一下捏小，最後一口吃掉，光從頭一路流到尾巴。這是牠最少見的動作。
- **黑洞外觀**：吃下黑洞後，全身變成發光的橘紅色，身邊有小行星繞著飛，維持 1 小時，斷電重開會接著倒數。
- **銀河大戰**：盤成一圈轉出一個大銀河，外星人的飛碟從裡面飛出來。龍會先轉頭對準再張嘴，用星星和吐息把牠們打跑，其他的魚嚇得躲到水底。

| 吃下黑洞後的黑洞外觀 |
|---|
| <img src="images/star_void.gif" alt="吃下黑洞後的黑洞外觀" width="260"> |

- **星座**：游過的地方點亮一顆顆星星，連成一條龍的星座。
- **分身**：往上游時分成兩條，一粉一青，各游一邊，在中間交錯一次。最後一起靠到中線，並排往上游，慢慢重疊，合成一條。

## 螃蟹

魚缸裡的管家，住在右邊的石洞。牠會自己決定要做什麼，不需要操作。

| 散步 | 揮鉗子 | 躲在水草後面 |
|---|---|---|
| <img src="images/crab_walk.gif" alt="散步" width="260"> | <img src="images/crab_wave.gif" alt="揮鉗子" width="260"> | <img src="images/crab_hide.gif" alt="躲在水草後面" width="260"> |

| 從石洞抱出兩顆蛋 | 修剪水草 | 被嚇醒，把魚搬走 |
|---|---|---|
| <img src="images/crab_eggs.gif" alt="從石洞抱出兩顆蛋" width="260"> | <img src="images/crab_trim.gif" alt="修剪水草" width="260"> | <img src="images/crab_haul.gif" alt="被嚇醒，把魚搬走" width="260"> |

| 回家睡覺 | 騎龍 |
|---|---|
| <img src="images/crab_sleep.gif" alt="回家睡覺" width="260"> | <img src="images/scene_ride.gif" alt="騎龍" width="260"> |

- **散步、揮鉗子、躲水草**：平常的樣子，會隨機輪流。躲起來時會抓著水草，把它拉彎。
- **抱蛋**：重置後短按一下，或魚缸裡的魚全部離開後，牠會鑽進石洞摸出兩顆蛋，頂在鉗子上帶出來，一顆一顆放好，再開心地揮手。
- **修剪水草**：水草長得太長時，走過去剪短，碎葉會飄下來。
- **搬魚**：有魚沉到缸底時，牠會走過去把魚拖出畫面。如果牠正在石洞裡，會先被「咚」一聲嚇得跳起來。
- **回家睡覺**：平常偶爾回石洞休息；每 4～5 小時會睡 20 分鐘，洞口飄出 Zzz。
- **被雪球埋住**：雪花魚的雪球有時會砸中牠，整隻埋在雪堆裡，只露出眼睛，再左右搖晃把雪抖掉。
- **騎龍**：神龍有時會從下面把牠載起來游一圈，牠會慌張地揮鉗子、冒冷汗，被放下後還會頭暈一下。
- **換班**：螃蟹的壽命約 8～11 天，會慢慢長大。牠離開後，會有一隻小螃蟹從外面進來接班。

## 水母

<p align="center"><img src="images/jellyfish.gif" alt="水母" width="186"></p>

傘帽一收就往上衝，張開後慢慢往下飄，一直在魚缸裡來回漂游。傘帽是半透明的，觸手上有光點往下流。

偶爾還會表演：衝刺噴泡泡、收起來慢慢往下沉，或發出一圈圈的光。

| 衝刺噴泡泡 | 發光圈 | 收起來慢慢沉 |
|---|---|---|
| <img src="images/jelly_dash.gif" alt="衝刺噴泡泡" width="219"> | <img src="images/jelly_glow.gif" alt="發光圈" width="219"> | <img src="images/jelly_sink.gif" alt="收起來慢慢沉" width="219"> |

## 特效

| 海水過場 | 跨年倒數和煙花 |
|---|---|
| <img src="images/scene_wipe.gif" alt="海水過場" width="260"> | <img src="images/scene_fireworks.gif" alt="跨年倒數和煙花" width="260"> |

- **稀有魚**：星環、星光、飄雲、雪花和電弧，見[魚的種類](#魚的種類)；離開時也有專屬的光環
- **水面**：會起伏的波光，飼料入水和大泡泡浮上來時有漣漪
- **換畫面**：一波帶泡泡的海水往上刷過去
- **小動作**：愛心、Zzz、生氣記號、碎草葉、泡泡

## 節日裝飾

節日前 3 天到後 2 天，魚會換上節日造型。

| 節日 | 造型 | 畫面 |
|---|---|---|
| 聖誕節（12/25） | 聖誕帽 | <img src="images/holiday_xmas.gif" alt="聖誕節（12/25）" width="240"> |
| 元旦（1/1） | 金色寶石皇冠 | <img src="images/holiday_newyear.gif" alt="元旦（1/1）" width="240"> |
| 農曆新年（初一） | 紅金財神帽 | <img src="images/holiday_cny.gif" alt="農曆新年（初一）" width="240"> |
| 元宵節 | 頭上頂一碗湯圓 | <img src="images/holiday_lantern.gif" alt="元宵節" width="207"> |
| 復活節 | 彩蛋殼帽 | <img src="images/holiday_easter.gif" alt="復活節" width="207"> |
| 春季（4/4） | 櫻花和小綠葉 | <img src="images/holiday_spring.gif" alt="春季（4/4）" width="240"> |
| 端午節 | 粽子帽 | <img src="images/holiday_dragonboat.gif" alt="端午節" width="207"> |
| 夏季（7/7） | 金框墨鏡 | <img src="images/holiday_summer.gif" alt="夏季（7/7）" width="240"> |
| 中秋節 | 用魚鰭提著紅金燈籠 | <img src="images/holiday_moon.gif" alt="中秋節" width="240"> |
| 萬聖節（10/31） | 女巫帽 | <img src="images/holiday_halloween.gif" alt="萬聖節（10/31）" width="240"> |

**跨年**：12 月 31 日最後 10 秒會倒數，接著放煙花並顯示新的年份，魚會聚在一起慶祝。

節日需要先[連接 WiFi](#連接-wifi) 對時。農曆新年、元宵節、端午節和中秋節的日期寫在程式裡，涵蓋 2027～2035 年。

## 連接 WiFi

WiFi 只用來**對時**，連上並對好時間後就會關掉。沒有連 WiFi 魚缸也能正常養魚，只是沒有下面這些功能：

- 節日造型和佈置
- 跨年倒數和煙花
- 夜間睡覺

| 開機連線 | 第一次設定 |
|---|---|
| <img src="images/screen_wifi.gif" alt="開機連線" width="300"> | <img src="images/screen_wifi_setup.png" alt="WiFi setup 畫面" width="300"> |

**第一次設定**
1. 開機後連不到已存的 WiFi，就會出現「WiFi setup」畫面。
2. 用手機連上 WiFi `CyberTank_Setup`。
3. 在跳出的網頁按「Connect WiFi」，選擇你的 WiFi 並輸入密碼；沒有跳出網頁就開啟 `http://192.168.4.1`。

- 帳號密碼只存在板子裡，下次開機會自己連線。
- 不想連線可以點一下跳過。之前有存過 WiFi 的話，之後會在背景自己重試。
- 停在這個畫面時，也會繼續找存過的 WiFi，找到就自己連上。

## Update 無線更新

不用接 USB，也不需要家裡的 WiFi，用手機或電腦的瀏覽器就能更新程式，魚缸的存檔會保留。

<p align="center"><img src="images/screen_update.gif" alt="Update 畫面" width="300"></p>

1. 在 Arduino IDE 選「草稿碼 > 匯出已編譯的二進位檔」，取得 `fish_v3.ino.bin`。
2. 重新開機，畫面下方出現「Tap to update」時點一下。
3. 手機或電腦連上 WiFi `Fish_Update`，用瀏覽器開啟 `http://192.168.4.1`。
4. 按「Update」，選擇 `.bin` 檔上傳。小魚游到哪裡就代表進度到哪裡，**過程中不要斷電**。
5. 完成後會自己重新開機。

- 板子上要已經有這個程式；第一次要用 [USB 燒錄](#編譯與燒錄)。
- 傳錯檔案會被拒絕；傳到一半斷線，仍會用原本的程式開機，可以再傳一次。
- 只檢查檔案是不是 ESP32-C3 的程式，分不出是給哪一塊板子的，請確認選對檔案。
- 想離開更新畫面，點一下就會照平常開機。

`CyberTank_Setup` 和 `Fish_Update` 都是沒有密碼的 WiFi 熱點，只在各自的畫面開啟。

## 生日驚喜

生日當天 0 點，畫面中間會長出一個大禮物，背景變黑，禮物會一直搖晃。點一下打開，魚缸裡就擺好蛋糕，還有氣球、彩紙和 HAPPY BIRTHDAY。

<img src="images/birthday.gif" alt="生日驚喜" width="219">

- 慶生的樣子會留一整天，魚也會戴上生日帽（限定魚不戴），短按一樣可以餵食。
- 過了半夜，蠟燭熄滅、氣球和帽子飄走、蛋糕收起來，再用海水過場回到平常的樣子。
- 當天如果重新開機，禮物會再出現一次。
- 需要先[連接 WiFi](#連接-wifi) 對時。日期在程式裡的 `BDAYS`，可以放好幾個。

## 硬體與接線

- ESP32-C3 開發板（4MB Flash）
- ST7789 SPI 螢幕，240×240
- 觸控模組（碰到時輸出高電位）
- 24.5mm 透鏡

| 功能 | GPIO |
|---|---|
| 螢幕 SCL | 4 |
| 螢幕 SDA | 6 |
| 螢幕 DC | 3 |
| 螢幕 CS | 7 |
| 螢幕 RST | 5 |
| 螢幕背光 | 10 |
| 觸控 GND | 0 |
| 觸控 VCC | 1 |
| 觸控 SIG | 2 |
| 按鍵（板載 BOOT） | 9 |

觸控模組的 GND 和 VCC 由 GPIO 0、1 供應。螢幕本身的電源接法不在程式裡，請依照你的螢幕模組規格接線。

## 開發環境

| 項目 | 版本 |
|---|---|
| Arduino ESP32 核心（Espressif） | 3.3.12 |
| LovyanGFX | 1.3.2 |
| WiFiManager（tzapu） | 2.0.17 |

以上是編譯這份程式時使用的版本，其他版本沒有測試過。

Arduino IDE 的「工具」選單設定：

| 設定 | 值 |
|---|---|
| Board | ESP32C3 Dev Module |
| **Partition Scheme** | **Custom** |
| CPU Frequency | 160MHz |
| Flash Mode | DIO |
| Flash Frequency | 80MHz |
| Flash Size | 4MB |
| USB CDC On Boot | Enabled |

Partition Scheme 一定要選 Custom，並讓 `partitions.csv` 和 `fish_v3.ino` 放在同一個資料夾：它把 4MB 分成兩個 1,984KB 的程式區，預設的程式區放不下，而且無線更新需要兩個程式區。上傳時 IDE 顯示的程式上限可能是 16MB，那是錯的，真正的上限是 2,031,616 bytes。Flash Mode 要選 DIO。

如果板子上原本是用 Minimal SPIFFS 燒的舊版，第一次要用 USB 燒錄，才會換成新的分割區。

## 編譯與燒錄

**用 USB**
1. 安裝上面的 ESP32 核心和兩個函式庫。
2. 用 Arduino IDE 開啟 `fish_v3/fish_v3.ino`。
3. 依照上表設定，選擇連接埠後上傳。

已經燒過一次之後，也可以用 [Update 無線更新](#update-無線更新)。

## 操作方式

觸控和 BOOT 鍵的作用相同。

| 操作 | 效果 |
|---|---|
| 短按 | 餵食；重置後的第一下是叫螃蟹去拿蛋；會吵醒睡著的魚，有神龍或限定魚在發光等告別時，這一下只送牠離開，不撒飼料 |
| 按住 6 秒 | 重置魚缸；螃蟹會等你短按一下，才去拿兩顆蛋重新開始 |

## 可調整的設定

都在 `fish_v3.ino` 開頭附近：

| 名稱 | 用途 |
|---|---|
| `DEMO_FAST_MODE` | 改成 `true` 會大幅加快成長和孵化，方便測試 |
| `VIEW_X0`、`VIEW_X1`、`VIEW_Y0`、`VIEW_Y1` | 透鏡看得到的範圍 |
| `SCREEN_ROTATION` | 螢幕方向 |
| `LCD_SPI_HZ` | 螢幕傳輸速度；出現雜點時可改回 `32000000UL` |
| `FORCE_HOLIDAY_TEST`、`FORCE_NYE_TEST` | 強制顯示節日造型或跨年畫面，用來測試 |

## 檔案結構

```
Fish_Tank/
├── README.md          # 繁體中文
├── README.en.md       # 英文
├── LICENSE            # CC BY-NC 4.0 授權全文
├── images/            # README 用的圖片和動畫
└── fish_v3/
    ├── fish_v3.ino    # 全部的程式和像素圖
    └── partitions.csv # 4MB 空間怎麼分（Partition Scheme 選 Custom 時使用）
```

## 版權與授權

© 2026 LemonT06

電子魚缸這個想法不是我原創的，但魚缸裡的所有內容（魚、動畫和互動）都是我自己做的。

本專案的程式、像素圖和動畫採用 [CC BY-NC 4.0](https://creativecommons.org/licenses/by-nc/4.0/deed.zh-hant) 授權，全文見 [LICENSE](LICENSE)。你可以分享和修改，但要標明作者 LemonT06、附上授權連結、註明有沒有修改，而且不能用於商業用途。

使用的函式庫（LovyanGFX、WiFiManager 等）依各自的授權條款。
