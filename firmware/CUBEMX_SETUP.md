# Создание и настройка проекта STM32CubeIDE 1.10.1 для платы OFET (STM32F407ZET6)

Пошаговая инструкция: что и где нажать. CubeMX в этой версии встроен в CubeIDE: он открывается, когда открыт файл проекта `.ioc`.

Что получится в конце: проект `C:\OFET\firmware\ofet_fw`, который собирается, прошивается через ST-LINK, мигает светодиодом, пишет строку в UART и отвечает на `ping` по сети. Дальше в него будет подключена готовая логика (`firmware/ofet_core`), связка с железом и сетевой сервер.

Если какой-то настройки нет или она называется иначе, пропустите её и напишите, как называется у вас: допишу.

---

## Шаг 1. Создать проект

1. Запустить CubeIDE. В окне «Select a directory as workspace» указать **`C:\OFET\firmware`** -> Launch. (Если окно не появилось: File -> Switch Workspace -> Other.)
2. File -> New -> **STM32 Project**. Первый раз окно открывается долго (CubeIDE скачивает список МК).
3. Вкладка **MCU/MPU Selector**. В поле **Commercial Part Number** ввести `STM32F407ZET6`. В таблице справа внизу выделить строку `STM32F407ZETx` -> **Next**.
4. Окно Setup STM32 project:
   - Project Name: **`ofet_fw`**;
   - Use default location: оставить галочку (путь станет `C:\OFET\firmware\ofet_fw`);
   - Targeted Language: **C**; Targeted Binary Type: **Executable**; Targeted Project Type: **STM32Cube** -> **Next**.
5. Окно Firmware Library Package Setup: выбрать установленный пакет **STM32Cube FW_F4 V1.27.x** (или новее, какой есть), Code Generator Options: **Copy only the necessary library files** -> **Finish**.
6. Вопрос «Initialize all peripherals with their default Mode?» -> **No**. Вопрос «Open associated perspective?» -> Yes.
7. Откроется вкладка **ofet_fw.ioc**: в центре картинка корпуса МК (вкладка Pinout & Configuration), слева список разделов (System Core, Analog, Timers, Connectivity, Middleware). Сверху вкладки: Pinout & Configuration, **Clock Configuration**, **Project Manager**.

Как работать с картинкой корпуса: колесо мыши = масштаб, перетаскивание = сдвиг. Найти вывод по имени: поле поиска под картинкой (значок лупы), ввести например `PG10`, вывод замигает. **Левый щелчок по выводу** = список функций (GPIO_Output, GPIO_Input, ETH_..., I2C2_SDA и т. д.). **Правый щелчок** -> Enter User Label = своё имя вывода.

---

## Шаг 2. SYS и RCC (System Core)

Слева **System Core**:

1. **SYS** -> Debug = **Serial Wire**. Выводы PA13, PA14 станут зелёными. Без этого после первой прошивки ST-LINK перестанет подключаться к плате. Timebase Source = **SysTick**.
2. **RCC** -> High Speed Clock (HSE) = **Crystal/Ceramic Resonator** (кварц 8 МГц на PH0, PH1). Low Speed Clock (LSE) = **Disable**.

## Шаг 3. Ethernet: делать раньше остальных выводов

Сначала Ethernet, потому что CubeMX по умолчанию ставит его на выводы PG11, PG13, PG14, а они нужны нам для реле коммутатора.

1. Слева **Connectivity -> ETH** -> Mode = **RMII**.
2. На картинке корпуса проверить, где оказались сигналы ETH (выводы станут зелёными с подписями). Нужно так:

| Сигнал | Вывод |
|---|---|
| ETH_REF_CLK | PA1 |
| ETH_MDIO | PA2 |
| ETH_CRS_DV | PA7 |
| ETH_MDC | PC1 |
| ETH_RXD0 | PC4 |
| ETH_RXD1 | PC5 |
| ETH_TX_EN | **PB11** |
| ETH_TXD0 | **PB12** |
| ETH_TXD1 | **PB13** |

3. Если ETH_TX_EN, ETH_TXD0, ETH_TXD1 стоят на PG11, PG13, PG14: найти **PB11**, левый щелчок -> **ETH_TX_EN**. Так же **PB12** -> **ETH_TXD0**, **PB13** -> **ETH_TXD1**. Функция сама уйдёт с PG.
4. Внизу, в окне настроек ETH:
   - вкладка **Parameter Settings**: Ethernet MAC Address оставить `00:80:E1:00:00:00`. Если есть параметр PHY Address, поставить **0**. Если есть Rx Mode, поставить Interrupt Mode;
   - вкладка **NVIC Settings**: галочка **Ethernet global interrupt**;
   - вкладка **GPIO Settings**: выделить все строки ETH (Shift + щелчок) и поставить Maximum output speed = **Very High**.

## Шаг 4. Выводы общего назначения

Для каждого вывода из таблицы: найти на картинке, **левый щелчок** -> функция, **правый щелчок** -> Enter User Label -> метка. Затем слева **System Core -> GPIO**, вкладка GPIO, выделить строку вывода и внизу задать параметры.

### 4.1 Служебные

| Вывод | Функция | Метка | GPIO output level | GPIO mode | Pull |
|---|---|---|---|---|---|
| PC13 | GPIO_Output | `LED` | Low | Output Push Pull | No pull-up and no pull-down |
| PA3 | GPIO_Output | `ETH_NRST` | **High** | Output Push Pull | No pull-up and no pull-down |
| PA6 | GPIO_Input | `ETH_NINT` | | | No pull-up and no pull-down |

PA3 это сброс микросхемы PHY (активный низкий уровень): должен быть в 1, иначе Ethernet не заработает.

### 4.2 Реле диапазонов ТИА (обратная связь FB1...FB7)

FB1 = диапазон 1 (1 кОм, до 1,5 мА), ..., FB7 = диапазон 7 (около 1 ГОм, нА и пА).

| Вывод | Метка | | Вывод | Метка |
|---|---|---|---|---|
| PG0 | `FB1_SET` | | PF15 | `FB1_RST` |
| PF14 | `FB2_SET` | | PF13 | `FB2_RST` |
| PF12 | `FB3_SET` | | PF11 | `FB3_RST` |
| PB2 | `FB4_SET` | | PE12 | `FB4_RST` |
| PE11 | `FB5_SET` | | PE10 | `FB5_RST` |
| PE9 | `FB6_SET` | | PE8 | `FB6_RST` |
| PE7 | `FB7_SET` | | PG1 | `FB7_RST` |

### 4.3 Коммутатор транзисторов

| Вывод | Метка | Что делает |
|---|---|---|
| PG10 | `SEL_CH1` | SET реле 1 и 4 |
| PG11 | `SEL_CH2` | RESET реле 1 и 4 |
| PG12 | `SEL_CH3` | SET реле 2 |
| PG13 | `SEL_CH4` | RESET реле 2 |
| PG14 | `SEL_CH5` | SET реле 3 |
| PG15 | `SEL_CH6` | RESET реле 3 |

Параметры для всех 20 линий реле (4.2 и 4.3) одинаковые: функция **GPIO_Output**, GPIO output level **Low**, GPIO mode **Output Push Pull**, Pull **No pull-up and no pull-down** (подтяжки к GND 100 кОм уже стоят на затворах ключей), Maximum output speed **Low**. В таблице GPIO можно выделить сразу много строк (Ctrl + щелчок) и поменять параметры всем вместе.

Линии RESET (`FBx_RST`, `SEL_CH2/4/6`) с нынешними моностабильными реле не используются, прошивка держит их в 0. Настроить их выходами всё равно нужно: при переходе на бистабильные реле менять в CubeMX ничего не придётся.

PB2 одновременно вывод BOOT1. Он влияет на загрузку только при BOOT0 = 1 (перемычка S2), в обычной работе это простой выход.

Метки важны: по ним CubeMX создаст в коде имена `FB1_SET_Pin`, `FB1_SET_GPIO_Port` и т. д. Если вывод потом переедет, достаточно переставить метку в CubeMX, код менять не придётся.

## Шаг 5. Тактирование (вкладка Clock Configuration)

Перейти на вкладку **Clock Configuration** (сверху).

1. Слева в поле **Input frequency** (у HSE) вписать **8**.
2. **PLL Source Mux**: переключатель на **HSE**.
3. **System Clock Mux**: переключатель на **PLLCLK**.
4. В поле **HCLK (MHz)** вписать **168** и нажать Enter. CubeMX сам подберёт делители.
5. Проверить: /M = 8, *N = 336, /P = 2, /Q = 7; APB1 Prescaler = /4 (42 МГц); APB2 Prescaler = /2 (84 МГц). Если какие-то поля красные: кнопка **Resolve Clock Issues** сверху.

## Шаг 6. LwIP (сетевая библиотека)

Вкладка Pinout & Configuration, слева **Middleware -> LWIP** -> галочка **Enabled** (пункт активен только после включения ETH на шаге 3).

Внизу вкладки настроек LwIP:

1. **Platform Settings**: в строке LAN8742 / Driver_PHY выбрать **LAN8742** (у нашего LAN8710A те же регистры). Без этого CubeMX выдаст ошибку при генерации.
2. **General Settings**: LWIP_DHCP = **Enabled**. IP Address, Netmask, Gateway оставить нулями.
3. **Key Options**: включить переключатель **Show Advanced Parameters** вверху списка, затем:
   - MEM_SIZE = **16384**;
   - TCP_MSS = **1460**, TCP_SND_BUF = **5840**, TCP_WND = **5840**;
   - MEMP_NUM_TCP_SEG = **32** (после увеличения TCP_SND_BUF CubeMX требует не меньше 17; 32 с запасом, это несколько сотен байт памяти);
   - LWIP_NETIF_LINK_CALLBACK = **Enabled**;
   - LWIP_AUTOIP и LWIP_DHCP_AUTOIP_COOP: в CubeIDE 1.10.1 этих строк в списке нет. Ничего делать не нужно: включаются в коде, в файле `LWIP/Target/lwipopts.h` внутри блока `USER CODE` (сделаю при подключении сетевой части).
4. FreeRTOS **не включать**.

## Шаг 7. АЦП, таймер запуска АЦП, DMA

### ADC3 (Analog -> ADC3)

1. Отметить галочки **IN4** (PF6) и **IN5** (PF7). Выводы станут зелёными.
2. Вкладка **Parameter Settings**:
   - ADC_Settings: Clock Prescaler = **PCLK2 divided by 4**; Resolution = **12 bits**; Data Alignment = Right; Scan Conversion Mode = **Enabled**; Continuous Conversion Mode = **Disabled**; Discontinuous Conversion Mode = Disabled; DMA Continuous Requests = **Enabled**; End Of Conversion Selection = **EOC flag at the end of all conversions**;
   - ADC_Regular_ConversionMode: Number Of Conversion = **2**; External Trigger Conversion Source = **Timer 3 Trigger Out event**; External Trigger Conversion Edge = **Trigger detection on the rising edge**;
   - Rank 1: Channel = **Channel 4**, Sampling Time = **480 Cycles**;
   - Rank 2: Channel = **Channel 5**, Sampling Time = **480 Cycles**.
3. Вкладка **DMA Settings** -> кнопка **Add** -> в столбце DMA Request выбрать **ADC3**. Ниже: Mode = **Circular**, Increment Address: галочка только у **Memory**, Data Width = **Half Word** / **Half Word**.

PF7 (Channel 5) = Uтиа, выход ТИА через ФНЧ. PF6 (Channel 4) пока не подключён: он оставлен под Uсм, если позже будет проведён провод от выхода повторителя Uсм. Настроить нужно оба, неподключённый вход ничему не мешает.

### TIM3 (Timers -> TIM3)

- Clock Source = **Internal Clock**.
- Parameter Settings: Prescaler = **83**, Counter Mode = Up, Counter Period = **199**, auto-reload preload = Enable. Получается 84 МГц / 84 / 200 = 5 кГц: АЦП делает 5000 измерений пары каналов в секунду, ровно 100 за период сети 20 мс.
- Trigger Output (TRGO) Parameters: Trigger Event Selection = **Update Event**.

TIM2 не трогать: на PA0 приходит вход Frequency (TIM2_ETR).

## Шаг 8. I2C2 для ЦАП и USART6 для отладки

### I2C2 (Connectivity -> I2C2)

1. I2C = **I2C**.
2. Проверить выводы: **PF0 = I2C2_SDA**, **PF1 = I2C2_SCL**. Если CubeMX поставил другие (например PB10, PB11): найти PF0, левый щелчок -> I2C2_SDA; PF1 -> I2C2_SCL.
3. Parameter Settings: I2C Speed Mode = **Standard Mode** (100 кГц: провода до макетной платы длинные, так надёжнее).
4. GPIO Settings: у PF0 и PF1 Pull = **No pull-up and no pull-down**, GPIO mode = **Alternate Function Open Drain** (так по умолчанию). Подтяжки внешние, к +5 В (см. раздел «Подключение ЦАП» ниже).

### USART6 (Connectivity -> USART6)

На плате есть свой USB-UART: разъём USB (как у принтера), CP2104, развязка ADUM3201, к PC6 / PC7.

1. Mode = **Asynchronous**. Выводы: **PC6 = USART6_TX**, **PC7 = USART6_RX**.
2. Parameter Settings: Baud Rate = **115200**, Word Length = 8 Bits, Parity = None, Stop Bits = 1.

## Шаг 9. Project Manager

Вкладка **Project Manager** (сверху):

1. Слева **Project**: Minimum Heap Size = **0x400**, Minimum Stack Size = **0x1000**. Toolchain / IDE = STM32CubeIDE (не менять).
2. Слева **Code Generator**:
   - STM32Cube MCU packages and embedded software packs: **Copy only the necessary library files**;
   - **Generate peripheral initialization as a pair of '.c/.h' files per peripheral**: галочка;
   - **Keep User Code when re-generating**: галочка;
   - **Delete previously generated files when not re-generated**: галочка;
   - **Set all free pins as analog**: **без** галочки.
3. Сохранить: **Ctrl+S**. На вопрос «Do you want to generate Code?» -> **Yes**. Если CubeIDE предупредит о проблемах (Warnings), нажать Yes и прочитать список: красные ошибки надо исправить, жёлтые предупреждения можно прислать мне.

## Шаг 10. Первая проверка: сборка, прошивка, светодиод, UART, ping

1. Слева в Project Explorer открыть `ofet_fw -> Core -> Src -> main.c`.
2. **Свой код писать только между строками `/* USER CODE BEGIN ... */` и `/* USER CODE END ... */`**: при повторной генерации CubeMX сохраняет только эти куски, всё остальное перезаписывает.
3. Вставить проверочный код в три места:
   ```c
   /* USER CODE BEGIN Includes */
   #include <string.h>
   /* USER CODE END Includes */
   ```
   ```c
     /* USER CODE BEGIN 2 */
     const char hello[] = "OFET: start\r\n";
     HAL_UART_Transmit(&huart6, (uint8_t *)hello, strlen(hello), 100);
     uint32_t t_led = 0;
     /* USER CODE END 2 */
   ```
   ```c
       /* USER CODE BEGIN 3 */
       if (HAL_GetTick() - t_led >= 500) {
         t_led = HAL_GetTick();
         HAL_GPIO_TogglePin(LED_GPIO_Port, LED_Pin);
       }
     }
     /* USER CODE END 3 */
   ```
   В главном цикле (`while (1)`) между `USER CODE END WHILE` и `USER CODE BEGIN 3` должна стоять строка `MX_LWIP_Process();`: CubeMX вставляет её сам. Если её нет, добавить в начало блока `USER CODE BEGIN 3`.
4. Собрать: **Project -> Build Project** (или молоток на панели). Во вкладке Console внизу: `Build Finished. 0 errors`.
5. Подключить ST-LINK (раздел «Программатор» ниже) и подать питание на плату.
6. **Run -> Debug As -> STM32 C/C++ Application**. В окне Edit Configuration, вкладка **Debugger**: Debug probe = **ST-LINK (ST-LINK GDB server)**, Interface = **SWD** -> OK. Прошивка загрузится, программа остановится в начале `main`: нажать **Resume** (F8, зелёный треугольник). Светодиод PC13 должен мигать два раза в секунду. Остановить отладку: красный квадрат. Прошить и запустить без отладчика: **Run -> Run** (Ctrl+F11).
7. **UART.** Подключить USB-кабель к разъёму USB на плате. В Windows: Диспетчер устройств -> Порты (COM и LPT): появится «Silicon Labs CP210x USB to UART Bridge (COMn)». Если устройство с восклицательным знаком, установить драйвер CP210x с сайта Silicon Labs. Открыть порт программой-терминалом (PuTTY: Connection type = Serial, Serial line = COMn, Speed = 115200; или Termite), нажать кнопку сброса платы SB1: должна прийти строка `OFET: start`.
8. **Сеть.** Подключить плату кабелем к роутеру, к которому подключён ПК. Адрес платы, выданный роутером, проще всего увидеть в отладочном выводе по UART (`IP=...`, код в разделе «Диагностика сети» ниже) или в списке клиентов в настройках роутера. Затем в командной строке Windows (`Win+R`, `cmd`) выполнить `ping <адрес>`. Если отвечает, Ethernet, PHY и LwIP работают. Команда `arp -a` показывает только адреса, с которыми ПК уже обменивался, поэтому плата появится в ней (с физическим адресом `00-80-e1-00-00-00`) только после `ping`.

## Шаг 11. Передать проект

В `C:\OFET\firmware\ofet_fw` должны быть: `ofet_fw.ioc`, `.project`, `.cproject`, `.mxproject`, папки `Core`, `Drivers`, `LWIP`, `Middlewares`, файлы `STM32F407ZETX_FLASH.ld` и `STM32F407ZETX_RAM.ld`. Не нужны: папки `Debug`, `Release`, `.settings`, а также `C:\OFET\firmware\.metadata` (служебная папка CubeIDE).

Заархивировать папку `ofet_fw` (без `Debug`) в zip и прислать в чат. Или загрузить этот zip в репозиторий на GitHub в ветку `claude/gifted-feynman-uof479`: Add file -> Upload files. Распакую и закоммичу сам.

---

## Подключение ЦАП (модули Adafruit STEMMA QT AD5693R)

| Вывод модуля | Куда |
|---|---|
| **Vin** | **+5 В** (иначе с Gain = 2 выход не дойдёт до 5 В) |
| GND | общий провод |
| SCL | PF1 |
| SDA | PF0 |
| A0 | у ЦАП затвора: GND или не подключать (адрес 0x4C); у ЦАП стока: к Vin (адрес 0x4E) |
| LDAC | не подключать (прошивка обновляет выход командой, которая от LDAC не зависит) |
| VREF | опорное 2,5 В: это Uоп для вычитающего усилителя на OPA2188 (по схеме `dac_stage_corrected`) |
| «+» и «-» (зелёная колодка) | выход ЦАП VOUT и земля: на вход формирователя |

**Подтяжки I2C.** На модулях Adafruit обычно уже стоят подтяжки SDA и SCL около 10 кОм к Vin. Проверить мультиметром на обесточенном модуле: сопротивление между SDA и Vin. Если есть, отдельные подтяжки не нужны: два модуля параллельно дадут около 5 кОм к +5 В, это нормально. Если нет, поставить по одному резистору 4,7 кОм от SDA и от SCL к +5 В.

Почему к +5 В, а не к 3,3 В: ЦАП с питанием 5 В считает единицей напряжение от 0,7 * 5 = 3,5 В, а 3,3 В для него мало. Выводы МК PF0 и PF1 допускают 5 В (в даташите STM32F407 у них в столбце I/O structure стоит **FT**, five-volt tolerant; сверьте), а в режиме I2C они только прижимают линию к нулю. Поэтому согласователь уровней не нужен.

Провода от платы МК до макетной платы делать покороче (до 20...30 см), общий провод вести рядом с SDA и SCL.

**Питание модулей ЦАП.** Если +5 В для модулей берётся с макетной платы, обязательно соединить землю макетной платы с землёй платы МК (без общей земли I2C работать не будет). Удобнее брать +5 В с платы МК: тогда ЦАП включается вместе с МК и сразу настраивается прошивкой, и остаётся следить только за тем, чтобы ±18 В включались последними.

## Порядок включения питания (у ±18 В нет управления от МК)

Выход формирователя: Uвых = 6,8 * (Uоп - Uцап). Пока ЦАП не настроен (сразу после подачи 5 В на модуль), код ЦАП = 0, Uцап = 0, а опорное Uоп = 2,5 В уже есть. Значит, Uвых = 6,8 * 2,5 = **+17 В** на затворе и стоке. При моностабильных реле без питания подключён транзистор 1, то есть эти +17 В попадут на него. Прошивка опрашивает ЦАП каждые 20 мс, пока он не ответит, и сразу ставит его в ноль (Uвых = Uсм), а потом каждые 200 мс перезаписывает настройки ЦАП (если модуль на мгновение терял питание и сбросился). Но это работает, только если МК включён, прошит и видит ЦАП по I2C.

Поэтому:
- **включение**: сначала плата МК и модули ЦАП (+5 В), дождаться мигания светодиода, затем **±18 В**;
- **выключение**: сначала **±18 В**, затем остальное;
- при прошивке и отладке, когда МК остановлен отладчиком или ещё не прошит, держать **±18 В выключенными** (или образец отключённым).

Пока ±18 В нет, выход формирователя не может выдать напряжение, и ничего не произойдёт.

## Программатор (ST-LINK с платы Nucleo-F446RE)

1. На Nucleo снять **обе** перемычки CN2: встроенный ST-LINK отключается от МК самой Nucleo.
2. Разъём CN4 (SWD) на Nucleo соединить с разъёмом программирования платы OFET:

| CN4 | Сигнал | Плата OFET |
|---|---|---|
| 1 | VDD_TARGET (только измерение напряжения) | +3,3 В |
| 2 | SWCLK | PA14 |
| 3 | GND | GND |
| 4 | SWDIO | PA13 |
| 5 | NRST | NRST |
| 6 | SWO | PB3 (необязательно) |

3. Плата OFET питается от своего источника, Nucleo по USB от ПК.
4. Если CubeIDE пишет «No ST-LINK detected» или «Target not responding»: проверить перемычки CN2, землю, питание платы; в Debug Configurations -> Debugger: Reset behaviour = **Connect under reset**, SWD frequency = 1 МГц.

## Если что-то не так

| Признак | Что проверить |
|---|---|
| ошибка генерации про PHY | шаг 6, пункт 1 (Platform Settings -> LAN8742) |
| ошибки сборки после генерации | Project -> Clean, затем Build Project |
| светодиод не мигает | метка `LED` у PC13, код мигания в блоке USER CODE 3, нажат ли Resume |
| нет строки в терминале | номер COM-порта, 115200; PC6 = USART6_TX, PC7 = USART6_RX; драйвер CP210x |
| плата не видна в `arp -a` | светодиоды на разъёме Ethernet; PA3 = High; ETH на PB11...PB13, а не на PG; галочка Ethernet global interrupt |
| после прошивки ST-LINK не подключается | SYS -> Debug = Serial Wire; подключиться с Connect under reset |

## Диагностика сети

Если нужно посмотреть, что происходит с сетью, в блоке `USER CODE BEGIN 3` можно раз в секунду выводить в UART состояние PHY и адрес:

```c
/* USER CODE BEGIN PV */
extern struct netif gnetif;
extern ETH_HandleTypeDef heth;
/* USER CODE END PV */
...
uint32_t id1 = 0, id2 = 0, bsr = 0;
HAL_ETH_ReadPHYRegister(&heth, 0, 2, &id1);
HAL_ETH_ReadPHYRegister(&heth, 0, 3, &id2);
HAL_ETH_ReadPHYRegister(&heth, 0, 1, &bsr);
/* печать: PHY=id1:id2 BSR=bsr link=netif_is_link_up(&gnetif) IP=ip4addr_ntoa(netif_ip4_addr(&gnetif)) */
```

Нормальный результат на этой плате: `PHY=0007:C0F1 BSR=782D link=1 IP=192.168.1.xxx`. PHY 0007:C0F1 = LAN8710A отвечает; в BSR бит 2 = связь по кабелю есть, бит 5 = автосогласование скорости завершено.
