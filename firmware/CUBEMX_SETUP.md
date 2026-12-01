# Создание и настройка проекта STM32CubeIDE для платы OFET (STM32F407ZET6)

Пошаговая инструкция. Пункты с пометкой **TBD** ждут выводов, которые ещё не выбраны: их можно пропустить, создать проект без них и добавить позже (настройки сохраняются в файле `.ioc`, код пересоздаётся без потери своих вставок).

Что получится в конце: проект `C:\OFET\firmware\ofet_fw`, который собирается, прошивается через ST-LINK, мигает светодиодом и отвечает на `ping` по сети. Дальше в него будет подключена готовая логика (`firmware/ofet_core`) и написаны связка с железом и сетевой сервер.

---

## Шаг 0. Какая версия CubeIDE

В CubeIDE: Help -> About STM32CubeIDE.

- **Версия 1.x** (например 1.17, 1.19): настройка выводов и периферии (CubeMX) встроена в CubeIDE. Идите по разделу 1А.
- **Версия 2.x**: начиная с 2.0, ST убрали CubeMX из CubeIDE. Нужна отдельная программа **STM32CubeMX** (бесплатно на st.com), в ней настраивается периферия и создаётся проект, а CubeIDE только собирает и прошивает. Идите по разделу 1Б.

Дальше (шаги 2...10) окна настройки одинаковые в обоих случаях.

## Шаг 1А. Создать проект (CubeIDE 1.x)

1. При запуске CubeIDE спрашивает рабочую папку (Workspace). Укажите **`C:\OFET\firmware`**. Тогда проект сразу окажется в репозитории.
2. File -> New -> STM32 Project.
3. Вкладка «MCU/MPU Selector», в поле поиска «Commercial Part Number» ввести `STM32F407ZET6`, выбрать строку в таблице -> Next.
4. Project Name: **`ofet_fw`**. Галочку «Use default location» оставить (путь будет `C:\OFET\firmware\ofet_fw`). Targeted Language: C, Binary Type: Executable, Project Type: STM32Cube -> Next.
5. Firmware Package: последняя версия STM32Cube FW_F4, «Copy only the necessary library files» -> Finish. На вопрос «Initialize all peripherals with their default Mode?» ответить **No**.
6. Откроется `ofet_fw.ioc`: картинка корпуса МК и списки периферии слева. Это и есть CubeMX.

## Шаг 1Б. Создать проект (CubeIDE 2.x + STM32CubeMX)

1. Запустить STM32CubeMX -> File -> New Project.
2. Вкладка «MCU/MPU Selector», в поиске `STM32F407ZET6`, выбрать -> Start Project. На вопрос про периферию по умолчанию ответить No.
3. Дальше настроить всё по шагам 2...9 этой инструкции.
4. На вкладке Project Manager (шаг 9): Project Name `ofet_fw`, Project Location **`C:\OFET\firmware`**, Toolchain / IDE = **STM32CubeIDE**, галочка «Generate Under Root» включена.
5. Кнопка GENERATE CODE (справа вверху).
6. В CubeIDE: File -> Import -> General -> Existing Projects into Workspace -> Next -> Select root directory: `C:\OFET\firmware\ofet_fw` -> Finish.
7. Если потом нужно поменять настройки периферии: открыть `C:\OFET\firmware\ofet_fw\ofet_fw.ioc` в STM32CubeMX, изменить, снова GENERATE CODE, в CubeIDE правый щелчок по проекту -> Refresh.

---

## Шаг 2. System Core: SYS и RCC

Слева раздел **System Core**:

- **SYS**: Debug = **Serial Wire** (займёт PA13, PA14). Без этого после первой прошивки ST-LINK перестанет подключаться к плате. Timebase Source = SysTick.
- **RCC**: High Speed Clock (HSE) = **Crystal/Ceramic Resonator** (кварц BQ2 8 МГц на PH0, PH1). Low Speed Clock (LSE) = Disable (часы пока не нужны).

## Шаг 3. Тактирование (вкладка Clock Configuration)

1. Input frequency (слева) = **8** МГц.
2. PLL Source Mux = **HSE**.
3. System Clock Mux = **PLLCLK**.
4. В поле **HCLK** вписать **168** и нажать Enter. CubeMX сам подберёт делители. Проверить, что получилось: PLLM = 8, PLLN = 336, PLLP = 2, PLLQ = 7, APB1 = 42 МГц (делитель 4), APB2 = 84 МГц (делитель 2).
5. Если какое-то поле красное, нажать «Resolve Clock Issues».

## Шаг 4. Выводы общего назначения (GPIO)

На картинке корпуса щёлкнуть по выводу и выбрать функцию из списка. Затем правый щелчок по выводу -> Enter User Label: вписать метку. Потом в System Core -> GPIO выделить строку вывода и задать параметры.

| Вывод | Функция | Метка | GPIO output level | Mode | Pull |
|---|---|---|---|---|---|
| PC13 | GPIO_Output | `LED` | Low | Output Push Pull | No pull |
| PA3 | GPIO_Output | `ETH_NRST` | **High** | Output Push Pull | No pull |
| PA6 | GPIO_Input | `ETH_NINT` | | | No pull |

PA3 это сброс микросхемы PHY (активный низкий уровень): он должен быть в 1, иначе Ethernet не заработает.

**Линии реле (TBD: выводы).** Для каждой: GPIO_Output, Output level **Low**, Push Pull, No pull (подтяжки к GND 100 кОм уже стоят на плате), Maximum output speed Low. Метки:

| Метки | Сколько | Что это |
|---|---|---|
| `SEL_CH1` ... `SEL_CH6` | 6 | коммутатор транзисторов (CLAUDE.md, п. 3.5). При моностабильных реле используются CH1, CH3, CH5, остальные держатся в 0 |
| `RNG1_SET` ... `RNG7_SET` | 7 | реле диапазонов ТИА, обмотки SET (у моностабильных HFD3/5-SR это единственная обмотка) |
| `RNG1_RST` ... `RNG7_RST` | 7 | обмотки RESET (используются только с бистабильными HFD3/5-L2SR, иначе всегда 0) |
| `PWR18_EN` | 1 | включение питания ±18 В, если такая линия есть на плате |

Метки важны: по ним CubeMX создаст имена `SEL_CH1_Pin`, `SEL_CH1_GPIO_Port`, и код будет обращаться к линиям по понятным именам. Если вывод потом переедет, достаточно переставить метку в CubeMX, код менять не придётся.

## Шаг 5. Ethernet (Connectivity -> ETH)

1. Connectivity -> **ETH** -> Mode = **RMII**.
2. CubeMX сам назначит выводы, но часть может поставить не туда. Сверьте на картинке корпуса и при необходимости переставьте (щелчок по нужному выводу -> выбрать функцию ETH):

| Сигнал | Вывод |
|---|---|
| ETH_REF_CLK | PA1 |
| ETH_MDIO | PA2 |
| ETH_CRS_DV | PA7 |
| ETH_MDC | PC1 |
| ETH_RXD0 | PC4 |
| ETH_RXD1 | PC5 |
| ETH_TX_EN | **PB11** (по умолчанию может стать PG11) |
| ETH_TXD0 | **PB12** (может стать PG13) |
| ETH_TXD1 | **PB13** (может стать PG14) |

3. Parameter Settings: MAC Address оставить `00:80:E1:00:00:00`. Если есть поле PHY Address, то **0** (на схеме PHYAD0...2 подтянуты к GND).
4. NVIC Settings: **Ethernet global interrupt** = включить.
5. GPIO Settings: у всех выводов ETH Maximum output speed = **Very High**.

## Шаг 6. LwIP (Middleware -> LWIP)

1. Middleware and Software Packs -> **LWIP** -> Enabled (появится только после включения ETH).
2. Вкладка **Platform Settings**: Driver_PHY = **LAN8742** (у LAN8710A те же регистры; без выбора драйвера CubeMX не создаст код).
3. Вкладка **General Settings**: LWIP_DHCP = **Enabled**. IP Address, Netmask, Gateway оставить нулями.
4. Вкладка **Key Options**, включить кнопку «Show Advanced Parameters»:
   - MEM_SIZE = 16384;
   - TCP_MSS = 1460, TCP_SND_BUF = 5840, TCP_WND = 5840;
   - LWIP_NETIF_LINK_CALLBACK = Enabled;
   - LWIP_AUTOIP = **Enabled**, LWIP_DHCP_AUTOIP_COOP = **Enabled**, LWIP_DHCP_AUTOIP_COOP_TRIES = 3 (без роутера плата сама берёт адрес 169.254.x.x). Если этих параметров в списке нет, ничего страшного: допишу их в `lwipopts.h`.
5. FreeRTOS не включать. Без него CubeMX сделает LwIP в режиме NO_SYS и сам вставит вызов `MX_LWIP_Process()` в главный цикл.

## Шаг 7. АЦП, таймер, DMA

**ADC3** (Analog -> ADC3): отметить **IN4** (PF6, Uтиа) и **IN5** (PF7, Uсм).

Parameter Settings:
- Clock Prescaler = PCLK2 divided by 4; Resolution = 12 bits;
- Scan Conversion Mode = Enabled; Continuous Conversion Mode = Disabled; DMA Continuous Requests = Enabled;
- End Of Conversion Selection = EOC flag at the end of all conversions;
- Number Of Conversion = **2**: Rank 1 = Channel 4, Rank 2 = Channel 5, Sampling Time = **480 Cycles** у обоих;
- External Trigger Conversion Source = **Timer 3 Trigger Out event**, Edge = Rising edge.

DMA Settings -> Add -> **ADC3**: Stream = DMA2 Stream 0, Mode = **Circular**, Increment = Memory, Data Width = Half Word / Half Word.

**TIM3** (Timers -> TIM3): Clock Source = Internal Clock, Prescaler = **83**, Counter Period = **199** (84 МГц / 84 / 200 = 5 кГц: 100 отсчётов за 20 мс), Trigger Event Selection (TRGO) = **Update Event**.

TIM2 не трогать: на PA0 приходит вход Frequency (TIM2_ETR).

## Шаг 8. I2C для ЦАП и UART для отладки

**I2C (TBD: какой вариант).** Вариант А: I2C1 на **PB8 (SCL) / PB9 (SDA)**. Вариант Б: I2C2 на **PF1 (SCL) / PF0 (SDA)** (сети L6 / L5). PB6 занят сетью SPI_SS.
- Mode = I2C, Speed Mode = Standard Mode 100 кГц (для отладки; потом можно Fast 400 кГц).
- GPIO Settings: Pull = **No pull-up and no pull-down** (подтяжки внешние; к какому напряжению, см. CLAUDE.md, открытый вопрос 4).

**USART6** (Connectivity -> USART6), если будет USB-UART переходник: Mode = Asynchronous, 115200, 8 бит, без чётности, 1 стоп-бит. Выводы PC6 (TX), PC7 (RX). Через него прошивка будет печатать, что происходит (адрес платы, ошибки).

## Шаг 9. Project Manager

Вкладка **Project Manager**:
- Project: Linker Settings: Minimum Heap Size = 0x400, Minimum Stack Size = **0x1000**.
- Code Generator:
  - «Copy only the necessary library files»;
  - «Generate peripheral initialization as a pair of '.c/.h' files per peripheral» = включить;
  - «Keep User Code when re-generating» = включить;
  - «Set all free pins as analog» = **не** включать (на плате есть другие узлы, их выводы трогать не будем).

Сохранить (Ctrl+S). CubeIDE 1.x спросит «Do you want to generate Code?» -> Yes. В CubeMX (вариант 1Б) кнопка GENERATE CODE.

## Шаг 10. Первая проверка: сборка, прошивка, светодиод, ping

1. Открыть `Core/Src/main.c`. Свой код писать **только** между строками `/* USER CODE BEGIN ... */` и `/* USER CODE END ... */`: при повторной генерации CubeMX сохраняет только их.
2. Найти главный цикл и добавить мигание светодиодом без задержек (чтобы не мешать сети):
   ```c
     /* USER CODE BEGIN 2 */
     uint32_t t_led = 0;
     /* USER CODE END 2 */

     /* Infinite loop */
     /* USER CODE BEGIN WHILE */
     while (1)
     {
       /* USER CODE END WHILE */
       MX_LWIP_Process();
       /* USER CODE BEGIN 3 */
       if (HAL_GetTick() - t_led >= 500) {
         t_led = HAL_GetTick();
         HAL_GPIO_TogglePin(LED_GPIO_Port, LED_Pin);
       }
     }
     /* USER CODE END 3 */
   ```
   Строку `MX_LWIP_Process();` CubeMX вставляет сам; если её нет, добавить в блок `USER CODE BEGIN 3`.
3. Собрать: молоток на панели (Project -> Build Project). Внизу во вкладке Console должно быть `Build Finished. 0 errors`.
4. Подключить ST-LINK (раздел «Программатор» ниже), подать питание на плату.
5. Run -> Debug As -> STM32 C/C++ Application -> в окне настроек Debugger: Debug probe = ST-LINK (ST-LINK GDB server) -> OK. Прошивка загрузится, программа остановится в начале `main`, нажать Resume (F8). Светодиод должен мигать два раза в секунду. Без отладчика: Run -> Run (Ctrl+F11).
6. Сеть: подключить плату к роутеру, к которому подключён ПК. Через 10...20 с в командной строке Windows выполнить `arp -a`: в списке появится строка с физическим адресом **00-80-e1-00-00-00**, рядом её IP. Затем `ping <этот IP>`. Если отвечает, Ethernet, PHY и LwIP работают.

## Шаг 11. Передать проект в репозиторий

Что должно попасть в `firmware/ofet_fw/`: `ofet_fw.ioc`, `.project`, `.cproject`, `.mxproject`, папки `Core`, `Drivers`, `LWIP`, `Middlewares`, файл `STM32F407ZETX_FLASH.ld` (и `..._RAM.ld`). Не нужно: `Debug/`, `Release/`, `.settings/`, `.metadata/` (они в `.gitignore`).

Способы, от простого к удобному:
- заархивировать папку `ofet_fw` без `Debug` в zip и прислать в чат или загрузить на GitHub в ветку (Add file -> Upload files, один zip-файл): распакую и закоммичу сам;
- поставить **GitHub Desktop** (бесплатно): он показывает изменённые файлы и отправляет их в репозиторий кнопками, без командной строки. Дальше обмениваться проектом так будет проще всего.

---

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
4. Если CubeIDE пишет «No ST-LINK detected» или «Target not responding»: проверить перемычки CN2, землю, питание платы; в настройках Debug -> Debugger поставить Reset behaviour = Connect under reset и снизить SWD frequency до 1 МГц.

## Если что-то не так

| Признак | Что проверить |
|---|---|
| ошибка сборки после генерации | Project -> Clean, затем Build; если ошибка про PHY driver, шаг 6 пункт 2 |
| светодиод не мигает | PC13 метка `LED`, есть ли код мигания в блоке USER CODE 3, нажат ли Resume |
| плата не появляется в `arp -a` | светодиоды на разъёме Ethernet; PA3 = High (шаг 4); выводы ETH на PB11...PB13, а не на PG (шаг 5); прерывание ETH включено |
| после прошивки ST-LINK не подключается | SYS -> Debug = Serial Wire (шаг 2); подключиться с Connect under reset |
