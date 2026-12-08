	PRESERVE8			; 向链接器声明：本文件在任何调用点保持 8 字节栈对齐
	THUMB				; 指示汇编器按 Thumb 指令集编码（Cortex-M 只支持 Thumb 状态）

;==========================栈与堆配置=============================
Stack_Size	EQU	0x00000400	; 定义主栈大小为 1KB
	AREA	STACK, NOINIT, READWRITE, ALIGN=3	; 开启 STACK 段：不初始化、可读写、8 字节对齐（2^3=8）
Stack_Mem	SPACE	Stack_Size	; 预留 0x400 字节栈空间（满递减栈，从高地址向低地址生长）
__initial_sp			; 栈顶地址标签：紧跟 STACK 段末尾，具体数值由链接器计算填入向量表

Heap_Size	EQU	0x00000200	; 定义堆大小为 512B
	AREA	HEAP, NOINIT, READWRITE, ALIGN=3	; 开启 HEAP 段：不初始化、可读写、8 字节对齐
__heap_base			; 堆起始地址标签
Heap_Mem	SPACE	Heap_Size	; 预留 0x200 字节堆空间
__heap_limit			; 堆结束地址标签

;==========================中断向量表段===========================
	AREA	RESET, DATA, READONLY	; 开启向量表段：段名必须为 RESET，scatter 文件用 *.o (RESET, +First) 保证其排在 Flash 首位
	EXPORT	__Vectors		; 对外暴露向量表起始标签
	EXPORT	__Vectors_End		; 对外暴露向量表结束标签
	IMPORT	app_main		; 引用 main.s 中 EXPORT 的主程序入口标签
				; 程序语义，会拉入 C 库运行时，与 scatter 加载冲突报 L6915E

__Vectors	DCD	__initial_sp	; 0x0000 栈顶初值（复位时硬件自动装入主栈指针 MSP）
	DCD	Reset_Handler		; 0x0004 复位入口（复位时硬件自动装入程序计数器 PC）
	DCD	NMI_Handler		; 0x0008 不可屏蔽中断
	DCD	HardFault_Handler	; 0x000C 硬件错误
	DCD	MemManage_Handler	; 0x0010 存储器管理错误
	DCD	BusFault_Handler	; 0x0014 总线错误
	DCD	UsageFault_Handler	; 0x0018 用法错误
	DCD	0			; 0x001C 保留
	DCD	0			; 0x0020 保留
	DCD	0			; 0x0024 保留
	DCD	0			; 0x0028 保留
	DCD	SVC_Handler		; 0x002C 系统服务调用
	DCD	DebugMon_Handler	; 0x0030 调试监视
	DCD	0			; 0x0034 保留
	DCD	PendSV_Handler		; 0x0038 PendSV 可挂起系统服务
	DCD	SysTick_Handler	; 0x003C SysTick 滴答定时器
__Vectors_End

;==========================复位处理===============================
	AREA	|.text|, CODE, READONLY	; 开启代码段
	EXPORT	Reset_Handler		; 对外暴露复位入口标签，供向量表引用

Reset_Handler	PROC
	;------------开启 FPU 访问权限（CP10/CP11 完全访问）------------
	LDR	R0, =0xE000ED88	; 将 SCB->CPACR 绝对物理地址（系统控制块基地址 0xE000ED88）加载到 R0
	LDR	R1, [R0]	; 将 R0 指向的 CPACR 寄存器当前值读取到 R1
	ORR	R1, R1, #0x00F00000	; 将 bit23~22(CP11)、bit21~20(CP10) 置 1，开放 FPU 完全访问
	STR	R1, [R0]	; 将修改后的值写回 CPACR 寄存器
	DSB			; 数据同步屏障：等待上述写入真正落到硬件
	ISB			; 指令同步屏障：刷新流水线，使访问权限立即生效
	;------------设置主栈指针------------
	LDR	SP, =__initial_sp	; 将链接器解析出的栈顶地址装入主栈指针 MSP
	;------------跳转主程序------------
	LDR	R0, =app_main	; 将 app_main 标签地址（含 Thumb 位，bit0=1）加载到 R0
	BX	R0		; 跳转至 app_main 且不再返回
	ENDP

;==========================异常死循环集合=========================
NMI_Handler			; 不可屏蔽中断入口
	B	.		; 原地死循环
HardFault_Handler		; 硬件错误入口
	B	.
MemManage_Handler		; 存储器管理错误入口
	B	.
BusFault_Handler		; 总线错误入口
	B	.
UsageFault_Handler		; 用法错误入口
	B	.
SVC_Handler			; 系统服务调用入口
	B	.
DebugMon_Handler		; 调试监视入口
	B	.
PendSV_Handler			; PendSV 入口
	B	.
SysTick_Handler		; SysTick 入口
	B	.
Default_Handler		; 默认中断处理入口
	B	.

	END
