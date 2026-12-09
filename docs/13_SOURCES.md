# 依据与变更记录
## 用户资料
- 《智能监测v1.docx》及 CODEX_HANDOFF_Smart_Studio_Guardian_V1.md：历史题目、FreeRTOS、监控/艺术/AI目标；旧器件方案已被本版覆盖。
- 2026-12-09对话：用户确认NUCLEO+扩展PCB、5V风扇/灯、继电器、三块PCB、嘉立创EDA、PlatformIO、云部署、艺术主题；两普通S3、一S3 CAM、双继电器和INA219；门磁通断黑黄靠近导通、黑红远离导通。
- `ESP32-S3-SCH.pdf` p1 COREBOARD V1.4：CH343P、GPIO48板载灯、J1/J2映射、D1/D2/D3与IN-OUT；`ESP32-S3-Metric.pdf` / `ESP32-S3-inch.pdf` p1：板外形、排针间距；实际版本待测。
- `ESP32-S3CAM原理图.pdf` p1 DVP/SCCB、SD、USB_5V/VCC5V；p2板尺寸；p3 BOM N8，不能推定实际PSRAM；用户CAM针图与商品尺寸图；实际OV3660由用户声明。
- `esp32-s3_规格说明书-中文版.pdf` v1.9 §2.3/2.6/3：GPIO、存储与启动；`esp32-s3_技术手册-中文版.pdf` v1.5 §6/26/29/30/37/38 外设参考，不将芯片管脚与板排针混淆。
- `GMT024-8p10p-模块规格书_LCM SPEC.pdf` p4尺寸与8针定义、p5电路、p6内部电压、p7 SPI时序；`GMT024-8p电路原理图.pdf` p1 XC6206、BL S8050；`WM_GMT024-01（规格书）(1).pdf` p1裸屏（不是模块PCB）；`ST7789VW_ 控制芯片手册.pdf` §7.4.3、7.4.5、8.4、8.16、9初始化及命令。模块资料写ST7789V或兼容，VW为驱动参考，不宣称精确芯片丝印。
- `原理图.docx` EC11：10k上拉+RC滤波、KEY原理图有而实物称不可按压，按实物处理。
- 用户商品图：继电器、风扇、INA219、门磁、TFT、WS2812B。灯带60颗/m、10mm宽、1.9厚、16.30mm裁剪单元标称。照片不能代替未标注尺寸。
## 外部官方技术参考（核对日期2026-12-09）
- ST NUCLEO-F411RE https://www.st.com/en/evaluation-tools/nucleo-f411re.html
- ST UM1724 Rev17 §7.5.2/7.5.4、Arduino connector table https://www.st.com/resource/en/user_manual/dm00105823-nucleo-f401re-user-manual-stmicroelectronics.pdf （本次读取官方文本；网页截图服务未返回，制造前需本地复核板版本与排针）
- ST STM32F411xC/xE DS10314，产品页 https://www.st.com/en/microcontrollers-microprocessors/stm32f411re.html
- PlatformIO https://docs.platformio.org/en/latest/boards/ststm32/nucleo_f411re.html ; https://docs.platformio.org/en/latest/frameworks/espidf.html
- Espressif ESP-NOW https://docs.espressif.com/projects/esp-idf/en/release-v5.3/esp32s3/api-reference/network/esp_now.html （共同信道、callback与ACK）
- ESP LCD https://docs.espressif.com/projects/esp-idf/en/release-v5.4/esp32s3/api-reference/peripherals/lcd/spi_lcd.html
- Camera https://github.com/espressif/esp32-camera ; INA219 https://www.ti.com/product/INA219 ; FreeRTOS https://github.com/FreeRTOS/FreeRTOS-Kernel
引用用于实现与核对，不表示每个候选值由厂家验证。供应商规格/实物丝印不一致优先测量并记录。用户上传长篇技术手册未全部复制入包；如Codex需查阅原文，从原附件复制到references/private（不要公开分发）。
## Rev.1.0改动
C3→普通S3 Bridge，普通S3双22针；备用扩展板从必需项改模拟/可选。LCD由候选改ST7789系列、尺寸确认、SPI保守≤10MHz、背光电路确认。24灯/四光区、云VPS、三PCB、雕塑主题固定；全部协议字段及测试矩阵新增。供电预算因Bridge变更更新；原5V排针/USB方向差异需实测。
