# OOP-for-C 运行时设计文档

- 日期：2026-12-31
- 状态：待批准（第一版）
- 范围：完整可用的第一版
- 仓库：`oop-for-c`（当前不是 git 仓库）

## 1. 意图

这是一个学习项目：用**纯 C、纯 runtime** 实现一个自洽的面向对象框架，把 OOP 的每条原理（类、元类、消息派发、运行时组装字段与方法、引用计数、weak、autorelease）都在运行时里真实地搭出来、看得见、能验证。

因此设计的第一优先级是**自洽、可读、可调试**，不是性能。框架要能正常使用，用户类只在运行时里组装，不出现“用户手写 struct 或 vtable”的第二套做法。

## 2. 目标、非目标、反目标

### 目标

- 只依赖标准 C11 和标准库；OOP 实现不依赖任何编译器扩展或平台 API。
- 运行时构造类、元类、继承、实例方法、类方法、super 派发。
- 类对象本身是对象；类、元类、父类、父元类链完整。
- Method、Property、Selector 都是运行时对象；用户类的方法、字段（Property）都能在运行时组装。
- 所有方法执行只走统一的 `send`（及 `super` 变体）；参数和返回值只接受对象，原生值手动装箱、拆箱。
- 字段不直接暴露，只暴露 getter/setter，而 getter/setter 就是两个普通 Method，照样走 `send`。
- 完整的 MRC：retain/release、strong、weak（目标销毁自动置 nil）、copy、autorelease、可嵌套的 autorelease pool、返回值所有权规则。
- 一套可自洽运行的基础类、单元测试和一个完整示例程序。

### 非目标

- 不做 ARC 或任何编译器支持。
- 不做异常机制（try/catch/finally）。
- 不做方法找不到时的动态解析或消息转发钩子。
- 不做线程安全、锁、原子操作。
- 不做完整的 Unicode 语义（不按码点索引、不做字素簇、不做规范化、不做排序规则）。
- 不做不可变容器版本（String/Array/Dictionary 只有可变版）。
- 不做性能优化（不做方法缓存、不做内联汇编、不利用 ABI 技巧）。
- 不提供声明式类定义表或必需的宏 DSL。
- 不提供跨进程、序列化、KVO、block/闭包、网络、文件等功能。

### 反目标

- 用户为了建类去手写 C struct、函数指针表（vtable）或类描述结构体数组。
- `send` 接受 `int`、`double`、指针等原生值，或方法返回原生值。
- 走 Go 式“结构体嵌入 + 接口”，或只把 C 结构体包一层壳的“基于对象”做法。
- 给某个类写死专用派发路径，绕过元类、`send` 或 Method 对象。
- 为了功能方便引入编译器扩展或平台 API（`##__VA_ARGS__` 最多只能出现在可选宏糖里，且核心实现不依赖）。

## 3. 硬约束

- 语言：C11（`-std=c11`），只使用标准库头文件。
- 编译器/构建：GCC 15.2（本机），CMake；本仓库自己的代码以 `-Wall -Wextra -Wpedantic -Werror` 编译通过。禁用 GNU 扩展（`CMAKE_C_EXTENSIONS OFF`，GCC 用 `-std=c11` 而不是 `gnu11`）。
- 单线程：引用计数为普通整数，无锁、无原子操作。
- 失败即终止：所有违反契约的运行时用法打印诊断到 `stderr` 后 `abort()`；不返回错误码。
- 方法签名的 C 实现统一为 `id (*)(id self, Method cmd, const id *argv, size_t argc)`。
- 所有 C 层的“对象句柄类型”（`id`、`Class`、`SEL`、`Method`、`Property` 以及用户手里的对象变量）都是同一个指针类型 `id` 的别名，可直接作为 `send` 的可变参数传递。

## 4. 架构决策一览

| 主题 | 考虑过的方案 | 选定 | 理由 |
|---|---|---|---|
| 内核边界 | A 薄内核（ObjC runtime 式原语）；B 强自举；C 开放内核 struct | **A** | 内核保留注册类、加字段、查方法、`send`、引用计数等 C 原语；内置基类可手工打底；用户类只能走 runtime API |
| 字段布局 | A 先定型再实例化；B 完全动态槽表；C 混合 | **A** | 定型时算实例大小和偏移，对象一次分配；定型后不能再加字段，方法和替换仍可改 |
| 字段描述 | Ivar 与 Property 分离；合并为一 | **合并** | Property 就是字段的唯一运行时对象；不设独立 Ivar 对象；纯计算访问器只是普通方法 |
| 抽象类 | 不做；只加标志；标志 + 必须实现清单 | **标志 + 必须实现清单** | 派发本来就是动态查表，“虚”不需要额外机制；`Value` 禁止直接 `alloc`，定型时检查子类是否实现必须的选择器 |
| 返回值所有权 | A 选择器家族命名 + Method 标志；B 纯元数据声明；C 极简只有 `alloc` | **A** | `alloc`/`new`/`copy`/`mutableCopy` 家族 +1，其余 +0；Method 上记录标志，默认按名字推出，注册时可显式覆盖 |
| 线程模型 | A 单线程；B 线程安全；C 全局大锁 | **A** | 确定性、实现简单；多线程是以后有意识的移植 |
| nil | A 空指针 + Null 包装类；B Nil 单例对象 | **A** | nil 是 `(id)0`，`send(nil, ...)` 返回 nil；Null 只是把空装进容器的包装类 |
| 找不到方法 | A `abort`；B 动态补方法钩子；C 异常 | **A** | 打印接收者类名和选择器名后终止；不做异常和转发 |
| `send` 调法 | 1 变参 + 选择器冒号数定参数个数；2 显式数组；3 ObjC 式函数指针强转 | **1** | 调用处最像发消息；纯标准 C 变参；所有 IMP 形状统一，第二参数为找到的 Method 对象 |
| Number | A 单类 + 三档标签联合；B 抽象 Number 拆子类；C 只存一种 | **A** | 有符号 64 位 / 无符号 64 位 / double 三档；装箱拆箱走 C 函数原语 |
| String 字符模型 | A 字节串（UTF-8 透传）；B 按码点；C 纯 ASCII | **A** | 带长度字节 + 末尾 `'\0'`；`length` 是字节数 |
| 容器可变性 | A 只有可变版；B 不可变 + 可变两套 | **A** | String/Array/Dictionary 均可变；Dictionary 的键存入前一律 `copy` 一份 |
| 用户建类 API | A 过程式 runtime 原语；B 声明式表；C 先 A 后加宏糖 | **A**（C 作为以后的事） | 建类就是逐步调用运行时原语，不引入用户手填的 C 描述结构体 |
| 基础类清单 | 用户列举 + 架构师补充 | 见 6.9 | Object、ObjectMeta、Value、Number、Pointer、Null、String、Array、Dictionary、AutoreleasePool、Selector/Method/Property 描述类 |
| 第一版范围 | A 完整库 + 测试 + 示例；B 只库和测试；C 再加教程 | **A** | 完整可用：核心 + 全部基础类 + 单元测试 + 一个完整示例 + 构建脚本 |

## 5. 术语

- **对象**：以 `struct oop_object` 开头的内存块，第一个字段是 `isa`。
- **实例对象**：`isa` 指向某个普通类对象（例如某个 Number 实例）。
- **类对象**：描述一个类的对象，本身也是对象；`isa` 指向它的元类。
- **元类**：类对象的类。每个类 `C` 有元类 `M(C)`；根元类 `ObjectMeta` 的 `isa` 指向自己。
- **根类**：`Object`，唯一没有父类的类。
- **永生对象**：类、元类、Selector、Method、Property 实例和 Null 单例。`retain`/`release` 对它们是空操作，永不释放。
- **定型（finalize）**：类完成字段声明后，由运行时计算实例大小、字段偏移、检查抽象类要求，并标记为可实例化的步骤。
- **Selector（SEL）**：驻留唯一的不可变选择器对象，名字包含冒号（如 `setName:`）。
- **Method**：选择器 + IMP + 所属类 + 返回值所有权标志组成的对象。
- **Property**：字段的唯一运行时对象：名字、修饰、存储槽偏移、getter 和 setter 两个 Method。
- **IMP**：方法实现的 C 函数指针。
- **装箱/拆箱**：原生 C 值与对象之间的手动转换，通过运行时 C 函数原语完成。

## 6. 详细设计

### 6.1 值类型与对象头

公开头文件中的基本类型：

```c
typedef struct oop_object *id;
typedef id Class;
typedef id SEL;
typedef id Method;
typedef id Property;
typedef id (*IMP)(id self, Method cmd, const id *args, size_t argc);

#define nil ((id)0)
```

对象头（内核私有，用户不可见）：

```c
struct oop_object {
    Class isa;                       /* 指向类或元类 */
    size_t refcount;                 /* 强引用计数；永生对象不使用 */
    uint32_t flags;                  /* 至少含：IMMORTAL */
    struct oop_weak_link *weak_targets; /* 指向本对象的 weak 槽链表头 */
};
```

- 所有对象（实例、类对象、元类、Selector、Method、Property、Null 单例）都以该头部开头，因此 `object_getClass()` 可以统一读取 `isa`。
- 类对象/元类在对象头之后是 `struct oop_class` 的其余字段（见 6.2）；描述符对象和基础类实例在对象头之后是各自的私有数据。
- 普通实例在对象头之后是零个或多个**字段槽**。所有字段槽都是指针大小：strong/copy/assign 槽存 `id`；weak 槽存 `struct oop_weak_link *`（由通用访问器解释，getter/setter 之外无人直接读）。
- 字段偏移从对象基地址起算，统一为 `(char *)obj + property->offset`。
- 普通实例由 `calloc` 分配，字段槽初值为空（nil / 空 weak 链接），`isa` 与 `refcount = 1` 由 `alloc` 填入。
- 内存分配失败直接 `abort()` 并打印诊断；不做恢复。

### 6.2 类、元类与继承图

按 Objective-C 标准模型：

- 每个类 `C`（包括 `Object` 和内置类）都有一个元类 `M(C)`。
- `isa` 链：实例 → `C`；类对象 `C` → `M(C)`；所有元类 `M(C)` → `ObjectMeta`；`ObjectMeta` → `ObjectMeta`。
- `superclass` 链：类 `C` → 父类（`Object` 的父类为 nil）；元类 `M(C)` → `M(父类)`（“父元类”）；`ObjectMeta` 的父类是 `Object`。
- 根类 `Object` 的 `isa` 是 `ObjectMeta`，父类是 nil；`ObjectMeta` 的 `isa` 是 `ObjectMeta`，父类是 `Object`。
- 没有单独的 `Class` 类，也没有单独的 `Metaclass` 类。`Class` 只是 C 类型别名。类对象的类是它的元类；元类的类是根元类。
- 类的 `name` 是 C 字符串；元类的名字为 `"<类名>Meta"`（如 `"PersonMeta"`、`"ObjectMeta"`）。名字全局唯一，`class_create` 遇到重复名字直接终止。
- 元类有标记 `is_metaclass`；它们不能被 `alloc`。

方法查找：

- **实例方法**：从 `receiver->isa` 开始沿 `superclass` 链向上找，直到 nil。
- **类方法**：发给类对象 `C` 的消息从 `object_getClass(C)`（即 `M(C)`）开始，沿元类的 `superclass` 链向上找：`M(C) → M(父类) → … → ObjectMeta → Object → nil`。因此类方法可被继承，且类对象最终可以落到根类的实例方法上（ObjC 模型的有意结果）。
- 方法表是类对象上的链表，无缓存；每次 `send` 线性扫描。类方法不存在单独的存储，它就是“元类对象的方法表里的方法”。

类对象/元类的结构（内核私有）：

```c
struct oop_class {
    struct oop_object base;      /* isa, refcount, flags(含 IMMORTAL), weak_targets */
    const char *name;            /* 内核拥有的 C 字符串 */
    Class superclass;            /* 本类的父类（元类则为父元类；Object 为 nil；ObjectMeta 为 Object） */
    Class isa_metaclass;         /* 指向 M(this)，即 base.isa 的显式副本，便于内核使用 */
    Method methods;              /* 方法链表（含被替换后不再生效的旧 Method 不在此表） */
    Property properties;         /* 本类声明的字段（仅实例类使用；元类为空） */
    size_t instance_size;        /* 已定型：实例总字节数；需在定型后有效 */
    uint32_t class_flags;        /* FINALIZED | ABSTRACT | INTERNAL | METACLASS */
    SEL *required_selectors;     /* 抽象类要求子类实现的选择器数组，以 NULL 结尾；可空 */
    /* 构造期间的临时计数：本类声明的属性个数，可由 properties 链表求得 */
};
```

- `base.isa` 与 `isa_metaclass` 保持一致：普通类 `C` 两者都等于 `M(C)`；`M(C)` 两者都等于 `ObjectMeta`；`ObjectMeta` 两者都等于自己。
- `class_flags`：
  - `FINALIZED`：已定型。
  - `ABSTRACT`：禁止直接 `alloc`；目前 `Value` 置位，并带有必须实现的选择器清单。
  - `INTERNAL`：禁止 `alloc`，实例只能由内核创建；`Selector`、`Method`、`Property`、`Null` 四个类置位。
  - `METACLASS`：本身是元类，禁止 `alloc`。

**抽象类检查（定型时）**：对正在定型的类 `S`，沿父类链找到每个 `ABSTRACT` 祖先 `A`；对 `A->required_selectors` 中的每个选择器，必须在 `S` 到 `A`（不含 `A`）之间的某个类的**自身方法表**里找到实现；找不到就终止并报告缺少哪个选择器。`Value` 的必须实现清单是：`isEqual:`、`hash`、`copy`、`description`。`Value` 自身定型时不检查自己的清单；`Number`、`Pointer` 都必须实现这四项（它们确实实现了）。

基础类继承图：

```
Object（根类；元类 ObjectMeta）
├── Value（抽象）
│   ├── Number（具体）
│   └── Pointer（具体）
├── Null（INTERNAL；只有永生单例）
├── String
├── Array
├── Dictionary
├── AutoreleasePool
├── Selector（INTERNAL；其实例为 SEL）
├── Method（INTERNAL；其实例为 Method）
└── Property（INTERNAL；其实例为 Property）
```

内置类对象在 C 侧是全局变量，由 `oop_runtime_init()` 填好：

```c
extern Class Object, ObjectMeta, Value, Number, Pointer, Null, String, Array,
             Dictionary, AutoreleasePool, SelectorClass, MethodClass, PropertyClass;
```

`SelectorClass`、`MethodClass`、`PropertyClass` 只是为了避免与 C 类型名 `SEL`/`Method`/`Property` 冲突；它们对应的运行时类名分别是 `"Selector"`、`"Method"`、`"Property"`。

用户类可以继承任何非 `INTERNAL` 的具体类或抽象类（包括内置的 String、Array 等）；继承内置类时，用户字段槽追加在内置类 `instance_size` 之后。

### 6.3 Selector、Method、Property

#### 6.3.1 Selector

- 一个 Selector 对象是 `Selector` 类的实例，永生；由内核 `oop_selector` 结构承载：对象头 + `char *name`（内核拥有的副本）+ `size_t arity`。
- 驻留唯一：`sel_registerName(const char *name)` 先查驻留表，存在则返回同一个对象，否则新建并永久保存。任何两个 SEL 的指针相等当且仅当名字逐字节相等。
- 名字可以为空？不可以；空名字终止并报告。`arity` 等于名字中 `':'` 字符的个数（`"init"` → 0，`"setName:"` → 1，`"setObject:forKey:"` → 2）。不要求对名字做完整的 Objective-C 关键字语法校验。
- C API：`sel_registerName`、`sel_getName`、`sel_getArity`；宏 `#define sel(name) sel_registerName(name)` 只是糖。

#### 6.3.2 Method

- Method 对象是 `Method` 类的实例，永生；结构：对象头 + `SEL name` + `IMP imp` + `Class owner` + `int returns_owned` + `Property property`（生成属性访问器时指向对应 Property，否则为 nil）+ 链表 next。
- `IMP` 统一签名：

```c
typedef id (*IMP)(id self, Method cmd, const id *args, size_t argc);
```

- 每个方法体都从 `args[0..argc-1]` 取对象参数，总是返回一个 `id`；原本是 `void` 的方法返回 `nil`。`argc` 恒等于 `cmd` 所指向 Method 的选择器 `arity`；`cmd` 是**本次查找实际找到的 Method 对象**（含其 `owner`、`property` 和 `returns_owned`）。
- `owner` 是方法被安装到的那个类对象（可以是元类）；`super` 派发以 `owner` 的父类为起点。
- `returns_owned`：`OOP_OWNERSHIP_AUTO = -1` 时按选择器家族推导（见 6.7），否则使用显式传入的 `0`/`1`；非法值终止。`method_returnsOwned()` 返回最终标志。
- 同一个 C 函数（IMP）可以注册到多个类/多个选择器上；每次注册都会创建各自的 Method 对象。`class_replaceMethod` 也创建新的 Method 对象；旧对象永生但不再在方法表中，不会被释放。

#### 6.3.3 Property

- Property 对象是 `Property` 类的实例，永生；结构：对象头 + `char *name` + `unsigned attrs` + `size_t offset` + `Class owner` + `Method getter` + `Method setter` + 链表 next。
- **Property 就是字段**：每个 Property 恰好对应一个存储槽（`offset` 在定型时填入）。没有独立的 Ivar/字段描述对象，也不支持“无存储槽的计算型 Property”；纯计算访问器直接用两个普通方法对。
- `attrs` 是以下四个位之一（`class_addProperty` 校验必须恰好有一位）：

```c
enum {
    OOP_PROP_STRONG = 1u << 0,   /* setter: retain 新值，release 旧值；dealloc 自动 release */
    OOP_PROP_WEAK   = 1u << 1,   /* setter: 登记弱槽；目标销毁自动置 nil；不 retain */
    OOP_PROP_COPY   = 1u << 2,   /* setter: 对新值发送 copy，替换旧值并 release 旧值；dealloc 自动 release */
    OOP_PROP_ASSIGN = 1u << 3    /* setter: 直接存，不 retain/release；悬空风险自负 */
};
```

- 属性名规则：`[a-z][A-Za-z0-9_]*`（首字符小写 ASCII 字母，其余字母/数字/下划线），否则终止。getter 选择器 = 属性名；setter 选择器 = `"set"` + 首字母大写后的属性名 + `":"`（`name` → `name` / `setName:`）。
- `class_addProperty(Class cls, const char *name, unsigned attrs)`：
  - 只能在 `cls` 定型前调用；已定型则终止并报告。
  - 同一类中已有同名 Property，或父类链上已有同名 Property → 终止。
  - 自动生成 getter/setter 两个 Method：`IMP` 分别是内核的两个通用访问器 `property_get_imp` / `property_set_imp`，`owner = cls`，`property = 新 Property`，`returns_owned` 显式设为 0（不受 `copy` 等属性名影响）。
  - 把这两个 Method 视为普通方法加入 `cls` 的方法表；若 `cls` 自身方法表中已存在同名选择器（用户先加了同名方法），终止。
  - 返回新 Property（永生、+0）。
- 访问器语义（`cmd->property` 提供 `offset` 与 `attrs`）：
  - **getter**：`argc` 必须为 0；strong/copy/assign 读取槽里的 `id` 返回（借出，+0）；weak 通过弱槽读取当前目标（可能为 nil）。
  - **setter**：`argc` 为 1，`new = args[0]`（允许 nil）；返回 `nil`。设旧值为 `old`（weak 用弱槽当前目标）：
    - `new == old`：完全不动，直接返回 nil。
    - strong：`oop_retain_raw(new)`；槽写入 `new`；`oop_release_raw(old)`。
    - copy：`id copied = send(new, sel("copy"))`（nil 会直接得到 nil；copy 返回的新对象 +1 归 setter/槽所有，与调用者对 `new` 的 +1 无关）；槽写入 `copied`；`oop_release_raw(old)`。
    - weak：`oop_weak_store(slot, new)`（内部先解除旧链接，再为新目标建立链接；nil 只解除）。
    - assign：槽直接写入 `new`。
  - getter/setter 若被用户用 `class_replaceMethod` 替换，Property 元数据仍保留，字段的清理规则仍按 Property 的 `attrs` 执行。
- 查询 API：`class_getProperty(cls, name)` 先查本类再沿父类链查找，找不到返回 nil；`property_getName`、`property_getAttributes`、`property_getOffset`（仅定型后合法，否则终止）、`property_getGetter`、`property_getSetter`。

### 6.4 类生命周期与公开运行时 API

#### 6.4.1 公开头文件签名

外部只包含伞头 `<oop/oop.h>`；`include/oop/oop.h` 自身只按顺序 `#include` 同目录下的领域子头 `oop_types.h`（句柄/IMP/宏/属性位）、`oop_class.h`（内置类全局对象、启动/查询、建类与定型）、`oop_method.h`（选择器与方法）、`oop_property.h`（属性）、`oop_message.h`（`send`/`sendSuper`）、`oop_value.h`（装箱/拆箱与 String/Null 入口）。外部与用户测试代码不直接包含这些子头。

```c
/* 启动 */
void oop_runtime_init(void);              /* 幂等；其他公开入口也会按需惰性初始化 */

/* 查询 */
Class object_getClass(id obj);            /* obj 为 nil 返回 nil；否则返回 isa */
const char *class_getName(Class cls);
Class class_getSuperclass(Class cls);
Class class_getMetaclass(Class cls);      /* 对类对象返回其 isa（元类） */
size_t class_getInstanceSize(Class cls);  /* 需已定型，否则先触发定型 */
int class_isFinalized(Class cls);

/* 建类 */
Class class_create(const char *name, Class superclass);
void class_finalize(Class cls);

/* 选择器 */
SEL sel_registerName(const char *name);
const char *sel_getName(SEL sel);
size_t sel_getArity(SEL sel);
#define sel(name) sel_registerName(name)

/* 方法 */
Method class_getMethod(Class cls, SEL name);              /* 沿父类链查找；无则 nil */
IMP class_getMethodImplementation(Class cls, SEL name);   /* 无则 NULL */
void class_addMethod(Class cls, SEL name, IMP imp, int returns_owned);
void class_addClassMethod(Class cls, SEL name, IMP imp, int returns_owned);
void class_replaceMethod(Class cls, SEL name, IMP imp, int returns_owned);
SEL method_getName(Method m);
IMP method_getImplementation(Method m);
Class method_getOwner(Method m);
int method_returnsOwned(Method m);

#define OOP_OWNERSHIP_AUTO      (-1)
#define OOP_RETURNS_NOT_OWNED   0
#define OOP_RETURNS_OWNED       1

/* 属性（字段） */
Property class_addProperty(Class cls, const char *name, unsigned attrs);
Property class_getProperty(Class cls, const char *name);  /* 沿父类链查找；无则 nil */
const char *property_getName(Property p);
unsigned property_getAttributes(Property p);
size_t property_getOffset(Property p);
Method property_getGetter(Property p);
Method property_getSetter(Property p);

/* 派发 */
id send(id receiver, SEL name, ...);
id sendSuper(id receiver, Method cmd, SEL name, ...);
```

- `class_addMethod` / `class_replaceMethod` 的 `cls` 可以是普通类，也可以是元类对象；`class_addClassMethod(cls, ...)` 等价于把方法加到 `cls->isa`（元类）上。
- `class_getProperties` 之类的枚举接口第一版不要求；需要时可直接通过 `class_getProperty` 查询已知名字，测试如需遍历可加内部接口。

#### 6.4.2 类生命周期规则

1. `class_create(name, superclass)`：要求运行时已初始化；`superclass` 不能为 nil（根类只能由内核启动时创建），且必须是已创建的类对象，否则终止。自动创建元类 `M(cls)`：`isa = ObjectMeta`，`superclass = superclass->isa`，名字 `"<name>Meta"`，带 `METACLASS` 与 `IMMORTAL`。普通类 `cls`：`isa = M(cls)`，`superclass = superclass`，无方法、无属性、未定型。名字与已有类或元类重复则终止。
2. 定型前：可以调用 `class_addProperty`（增加字段槽并生成访问器）和 `class_addMethod` / `class_addClassMethod` / `class_replaceMethod`（任意顺序）。属性与方法的唯一冲突规则见 6.3.3。
3. `class_finalize(cls)`：
   - 若已定型：直接返回。
   - 若自身是元类：直接标记完成并返回（元类不走字段布局）。
   - 若父类尚未定型：先递归定型父类。
   - 计算偏移：`offset = superclass->instance_size`；按 `cls->properties` 链表顺序为每个 Property 分配一个指针大小的槽（`p->offset = offset; offset += sizeof(id)`）；`cls->instance_size = offset`。
     - 内置类的 `instance_size` 由内核在启动时手工设定（例如 `sizeof(struct oop_string)`），且不通过 Property 声明内部 C 字段；这些内置类的属性链表为空。用户类继承内置类时，自然从内置类的 `instance_size` 之后追加槽位。
   - 执行 6.2 的抽象类必须实现选择器检查。
   - 标记 `FINALIZED`。
4. 定型后：`class_addProperty` 一律终止；方法仍可新增或替换，且对已存在实例立即生效（无缓存）。`class_addMethod` 遇到本类方法表已有同名选择器时终止；`class_replaceMethod` 存在则替换、不存在则添加（继承来的不算存在）。
5. 第一次对未定型类调用 `alloc` 时自动执行 `class_finalize`；此后若再尝试加属性则按已定型规则终止。

#### 6.4.3 用户建类示例（目标手感）

```c
static id Person_greet(id self, Method cmd, const id *args, size_t argc) {
    id name = send(self, sel("name"));       /* getter 也是 Method，走 send；借出 */
    id prefix = string_from_cstr("Hello, "); /* +1，归本方法所有 */
    id bang = string_from_cstr("!");         /* +1 */
    send(prefix, sel("appendString:"), name);
    send(prefix, sel("appendString:"), bang);
    send(bang, sel("release"));              /* 释放自己的 +1 */
    send(prefix, sel("autorelease"));        /* 转成 +0 再返回 */
    return prefix;                           /* 非 +1 家族 → 必须返回 +0 */
}

Class Person = class_create("Person", Object);
class_addProperty(Person, "name", OOP_PROP_STRONG);   /* 生成 name / setName: */
class_addProperty(Person, "friend", OOP_PROP_WEAK);   /* 生成 friend / setFriend: */
class_addProperty(Person, "age", OOP_PROP_COPY);      /* 生成 age / setAge: */
class_addMethod(Person, sel("greet"), Person_greet, OOP_OWNERSHIP_AUTO);
class_addClassMethod(Person, sel("species"), Person_species, OOP_OWNERSHIP_AUTO);
class_finalize(Person);

id p = send(send(Person, sel("alloc")), sel("init"));
id alice = string_from_cstr("Alice");        /* +1，归调用者所有 */
send(p, sel("setName:"), alice);             /* setter 自己 retain 一份，槽持有它自己的 +1 */
send(alice, sel("release"));                 /* 调用者仍须释放自己的 +1 */

id age = box_int(20);                        /* +1，归调用者所有 */
send(p, sel("setAge:"), age);                /* copy setter 向 age 发 copy，接管 copy 返回的 +1；age 的 +1 仍是调用者的 */
send(age, sel("release"));

id msg = send(p, sel("greet"));              /* +0；通常在池里，drain 时释放 */
send(p, sel("release"));
```

说明：setter 和容器对参数做的 retain/copy 是它们自己的一份新所有权，**不会消耗调用者已有的 +1**。示例中所有 +1 对象都由调用者自己 release 或 autorelease。`age` 用 copy 只是演示属性修饰：copy setter 向新值发送 `copy`（+1），把 copy 的返回值存入槽；`age` 自己的 +1 仍由调用者负责 release。

### 6.5 消息派发

#### 6.5.1 `send`

```c
id send(id receiver, SEL name, ...);
```

执行步骤：

1. 若 `receiver == nil`：立即返回 `nil`（不读取 `name`、不查表）。
2. 若 `name` 为 nil：终止并报告“nil selector”。
3. 惰性确保运行时已初始化。
4. `argc = sel_getArity(name)`（即选择器名字中的冒号数）。
5. `va_start(ap, name)`，连续读取 `argc` 个 `id` 到临时数组（`argc <= 16` 用栈上数组，否则 `malloc`，调用后释放）；`va_end`。
   - 调用者必须按选择器的冒号数准确传入对象；C 的可变参数机制无法在运行时验证实参个数和类型，传错属于调用方的错误。所有参数都应是对象指针（`id` 或其 typedef 别名）或 `nil`。
6. 从 `receiver->isa` 开始沿 `superclass` 链查找选择器（线性扫描各类自身方法表）；找到第一个匹配的 Method。
7. 找不到：向 `stderr` 打印接收者类名与选择器名（例如 `oop: unrecognized selector "foo:" sent to instance of class "Person"`），然后 `abort()`。
8. 调用 `m->imp(receiver, m, argv, argc)` 并返回其结果。

设计说明：`send` 不进行任何参数类型校验，也不做缓存；每次调用都重新沿链查找，因此运行时增改方法立即生效。方法体 `args` 指向的数组只在本次调用期间有效，需要长期保存参数对象时应 `retain`。

#### 6.5.2 `sendSuper`

```c
id sendSuper(id receiver, Method cmd, SEL name, ...);
```

- 用途：在方法实现内调用父类实现。`cmd` 传入当前方法的第二个参数（当前实际执行的 Method 对象）。
- 规则：`receiver == nil` 返回 nil；`cmd` 为 nil 或不是 Method 对象 → 终止。起点类 = `class_getSuperclass(method_getOwner(cmd))`；从起点类沿 `superclass` 链查找 `name`。起点为 nil 或查不到 → 终止（“no super implementation”）。
- 参数读取方式同 `send`（`argc` 由 `name` 的冒号数决定）。找到的新 Method 作为被调 IMP 的 `cmd` 传入，这样连续 `super` 调用能继续向更上层走。
- 类方法里的 `super` 同理：类方法的 `cmd->owner` 是元类，其 `superclass` 是父元类；根元类的父类是 `Object`，所以最终可以落到根类的实例方法（与普通类方法查找一致）。

#### 6.5.3 方法调用约定

- `IMP` 总是收到 `argc == sel_getArity(cmd->name)`；方法体必须自己确认参数语义（例如基类方法检查参数类型，不匹配就终止）。
- 方法总是返回对象；无返回值语义的方法返回 `nil`；`init` 返回 `self`（或失败时 nil）；`release` 返回 nil；`retain`、`autorelease` 返回 self。
- `init` 若返回 nil 或另一个对象，按 ObjC 惯例由 `init` 自己负责释放/接管 `self` 的所有权；基类 `init` 只返回 self，不做额外处理。

### 6.6 引用计数、weak、autorelease

#### 6.6.1 引用计数基本规则

- **永生对象**（`flags & IMMORTAL`，包括所有类、元类、Selector、Method、Property、Null 单例）：`oop_retain_raw`/`oop_release_raw` 为空操作；`retain` 返回 self，`release` 返回 nil；`retainCount` 返回 `UINT64_MAX`（装箱为无符号数）；`dealloc` 被发送给永生对象时终止并报告。
- **普通对象**：`alloc` 时 `refcount = 1`。
  - `oop_retain_raw(obj)`：nil 或永生对象直接返回；若 `refcount == 0` 终止（禁止复活正在销毁的对象）；否则 `refcount++`。
  - `oop_release_raw(obj)`：nil 或永生对象直接返回；若 `refcount == 0` 终止（过度释放）；否则 `refcount--`；若减到 0，进入销毁流程（6.6.2）。
- Object 的 MRC 方法都是普通方法，走 `send`：
  - `-retain`：`oop_retain_raw(self); return self;`
  - `-release`：`oop_release_raw(self); return nil;`
  - `-autorelease`：`oop_autorelease_add(self); return self;`
  - `-retainCount`：返回 `box_ullong(refcount 或 UINT64_MAX)` 并 autorelease（+0）。
- C 内核里需要增减引用计数的地方（属性 setter、容器增删元素、池 drain、dealloc 清理）直接调用 `oop_retain_raw` / `oop_release_raw`，而不是通过 `send`，以避免重入和额外分配。它们与 `-retain`/`-release` 的底层语义完全一致。

#### 6.6.2 销毁流程（`refcount` 从 1 减到 0）

1. 把 `refcount` 置为 0。
2. **清零所有指向自己的 weak 引用**：遍历 `self->weak_targets` 双向链表，对每个链接节点 `link`：`link->target = nil; link->prev = link->next = NULL;`；然后 `self->weak_targets = NULL`。链接节点本身不在这里释放——它由持有 weak 槽的对象（holder）拥有，holder 以后清理该槽时发现 `target == nil` 就只释放节点。
3. 通过普通派发调用 `dealloc`（查找并调用 `self` 的类链上找到的 `-dealloc`，第二个参数传找到的 Method 对象）。通常这是用户重写的 `dealloc`；它必须最终调用 `sendSuper(self, cmd, sel("dealloc"), ...)`，沿父类链落到根类 Object 的 `-dealloc`。
4. 根类 Object 的 `-dealloc`：
   - 若 `self` 是永生对象：终止（保护）。
   - 沿 `object_getClass(self)` 到 `Object` 的类链，遍历每个类的所有 Property：
     - `STRONG`/`COPY`：取槽里的对象，槽置 nil（先清槽），`oop_release_raw(值)`。
     - `WEAK`：取槽里的 `oop_weak_link *`；若非空且 `link->target != nil`，把该链接从目标的 `weak_targets` 链表中摘除；然后 `free(link)`；槽置空。
     - `ASSIGN`：只把槽置空，不 release。
   - 最后 `free(self)` 释放对象本身。
5. 返回调用点（`-release` 返回 nil）。

补充：

- 如果用户重写的 `dealloc` 没有调用 `super`，对象内存不会释放（泄漏），运行时不做额外补偿；这与 MRC 的常规责任一致。
- `dealloc` 期间不得 `retain` 自己（`refcount == 0` 会触发终止）。
- 强引用环不会自动打破；需要环上某条边用 weak（或手动断开），这是 MRC 的固有规则。

#### 6.6.3 weak 字段的实现

- weak 槽在内存里存的是 `oop_weak_link *`：

```c
struct oop_weak_link {
    id target;                      /* 目标对象；目标销毁后被置 nil */
    struct oop_weak_link *prev;     /* 目标对象 weak_targets 链表的前驱 */
    struct oop_weak_link *next;     /* 后继 */
};
```

- `oop_weak_load(id *slot)`：`link = *(oop_weak_link **)slot; return link ? link->target : nil;`
- `oop_weak_store(id *slot, id newTarget)`：
  1. 取旧链接 `oldLink`；`oldTarget = oldLink ? oldLink->target : nil`；若 `oldTarget == newTarget`，直接返回（覆盖 nil==nil 的情况）。
  2. 若 `oldLink` 非空：若 `oldLink->target != nil`，把 `oldLink` 从旧目标的 `weak_targets` 双向链表摘除；`free(oldLink)`；槽置 NULL。
  3. 若 `newTarget != nil`：分配新链接 `link`；`link->target = newTarget`；头插到 `newTarget->weak_targets`；槽指向 `link`。
- 目标销毁（6.6.2 第 2 步）后，所有指向它的链接 `target` 变成 nil 且已从目标链表摘除；holder 再次读 weak 得到 nil；holder 后续改槽或在 dealloc 清理该 weak 槽时：若 `link->target == nil` 就只 `free(link)`，不再操作目标链表。
- weak 指向永生对象（类、Selector 等）时链接永不失效（永生对象不销毁），getter 永远返回该对象。
- 单线程下无需任何锁。

#### 6.6.4 autorelease 与 AutoreleasePool

- 运行时维护一条全局自动释放池栈，`top` 指向当前最内层池。
- AutoreleasePool 是内置类，内部 C 数据（非 Property）：`id *objects; size_t count; size_t capacity; AutoreleasePool previous; int active;`（`previous` 指向压栈前的栈顶；`active` 表示已 init 且尚未 drain）。
- 创建：`send(send(AutoreleasePool, sel("alloc")), sel("init"))` 或 `send(AutoreleasePool, sel("new"))`；`init` 把自身压到池栈顶并置 `active = 1`；对已 active 的池再次 `init` 终止。`new` 继承自 Object，调用 alloc + init。
- `oop_autorelease_add(id obj)`（由 `-autorelease` 调用）：
  - `obj == nil` 或永生对象：直接返回（`autorelease` 仍返回 self）。
  - `obj` 是 AutoreleasePool：终止（池不能自己 autorelease 自己）。
  - 没有活跃池（`top == NULL`）：终止并报告“autorelease without an active pool”。
  - 把 `obj` 追加到 `top->objects`（必要时扩容，容量翻倍）；**不改变引用计数**：对象把自己已有的 +1 责任转交给池，池 drain 时对它调用一次 `oop_release_raw`。
- `drain`（AutoreleasePool 的实例方法，+0，返回 nil）：
  1. 若 `self` 不是当前栈顶或未 active：终止（嵌套池必须按后进先出顺序 drain）。
  2. 把 `self` 从池栈弹出（`top = self->previous`），`active = 0`；先弹出再释放对象，这样被释放对象的 `dealloc` 里再 `autorelease` 的新对象会进入外层池。
  3. 按对象**进入池的顺序**（从 0 到 count-1）逐个调用 `oop_release_raw`。
  4. 释放池的 `objects` 数组（置空、count=0）。
  5. 对池自身调用一次 `oop_release_raw(self)` 释放其初始 +1；池的 `dealloc` 只负责释放数组内存和对象内存（并断言自己不是 active：未 drain 就被释放是错误）。
  6. 返回 nil。**drain 之后该池对象已失效，不得再使用。**
- AutoreleasePool 重写 `-retain`、`-release`、`-autorelease` 为直接终止：“池只能由 init 压栈、由 drain 结束”。池的 `dealloc` 若发现 `active` 仍为 1（说明没有经过 drain 就被释放）终止。
- 需要自动释放的对象通常来自：非 +1 家族方法内部创建的新对象、装箱函数结果在返回前由调用方自行 autorelease 等。所有返回新对象且属于 +0 的方法，都必须在返回前对结果调用 `autorelease`；因此**调用这些方法时必须有活跃的自动释放池**，否则会按“autorelease without an active pool”终止。示例与测试都应把业务代码包在池里。

### 6.7 所有权约定（对应决策 A）

- **+1 家族**：选择器第一个词（第一个 `':'` 之前的完整子串；没有冒号则取整个名字）**恰好等于** `alloc`、`new`、`copy`、`mutableCopy` 之一时，默认 `returns_owned = 1`；其余默认 0。不做前缀/驼峰匹配（例如 `copyWithFoo:`、`newValue:`、`allocate:` 默认都是 +0）。注册方法时可用 `OOP_RETURNS_OWNED` / `OOP_RETURNS_NOT_OWNED` 显式覆盖。
- **+1（归调用者拥有）**：调用者负责最终通过 `release` 或 `autorelease` 释放一次。`alloc`、`new`、`copy`、`mutableCopy` 以及显式标为 owned 的方法属于此类。
- **+0（不归调用者）**：返回对象可能是借出的（borrowed，例如 getter、`objectAtIndex:`、`objectForKey:`）或 autoreleased 的（例如 `isEqual:` 返回的 Number、`description` 返回的 String、`allKeys` 返回的 Array）。调用者不得 release；若要跨池/跨原持有者继续持有，应自己 `retain`（之后自己 release）。
- **把 +1 对象作为参数传入**：被调方若需要持有该对象（strong/copy setter、Array 的 `addObject:`/`replaceObjectAtIndex:withObject:`、Dictionary 的 `setObject:forKey:` 等），会自行 retain 或 copy 一份——这是被调方自己的新所有权。调用者原有的 +1 不因此转移，仍须自己 `release` 或 `autorelease`。方法实现无法判断传入的参数是否 +1，所以不存在“被调方接管调用者 +1”的规则。
- **方法实现者的责任**：
  - 方法创建了新对象且不属于 +1 家族：返回前对该对象 `autorelease`，再以 +0 返回；此时需要活跃池。
  - 方法属于 +1 家族：返回未 autorelease 的 +1 对象。
  - 方法返回已有对象（借出）：不改变其引用计数。
  - setter 类方法返回 nil；`init` 返回 self。
- 运行时只负责在 Method 上记录标志和按属性修饰管理字段；**调用方是否遵守 +1/+0 无法在 C 里强制**，用错会泄漏或过度释放。
- `copy` 契约：`copy` 属于 +1 家族，必须返回调用者拥有的 +1 对象。Number、Pointer、Null 的 `copy` 返回 self 并 `oop_retain_raw(self)`（永生对象则直接返回 self）；String、Array、Dictionary 的 `copy` 返回独立的新副本（+1）。根类 Object 的默认 `copy` 直接终止并报告“copy not supported”；不可复制的用户类不重写 `copy` 即可。
- `new`：等价于对接收类 `alloc` 后对结果 `init`，返回 `init` 的结果（通常 self，+1）。
- 装箱函数（`box_*`、`string_from_*` 等）返回 +1 的新对象，调用者拥有；`null_object()` / `+null` 返回永生单例（+0）。`class_create` 返回的 Class、`sel_registerName` 返回的 SEL、`class_addProperty` 返回的 Property 均为永生 +0。

### 6.8 装箱与拆箱

因为 `send` 只接受对象，所有原生值与对象之间的转换只通过 C 函数原语完成，不走 `send`：

```c
/* Number：全部返回 +1 的新 Number，或从 Number 中取值 */
id box_bool(bool v);
id box_short(short v);
id box_ushort(unsigned short v);
id box_int(int v);
id box_uint(unsigned int v);
id box_long(long v);
id box_ulong(unsigned long v);
id box_llong(long long v);
id box_ullong(unsigned long long v);
id box_float(float v);
id box_double(double v);

bool unbox_bool(id n);
short unbox_short(id n);
unsigned short unbox_ushort(id n);
int unbox_int(id n);
unsigned int unbox_uint(id n);
long unbox_long(id n);
unsigned long unbox_ulong(id n);
long long unbox_llong(id n);
unsigned long long unbox_ullong(id n);
float unbox_float(id n);
double unbox_double(id n);

/* Pointer */
id box_ptr(void *p);          /* +1 */
void *unbox_ptr(id p);

/* 其他值类入口 */
id string_from_cstr(const char *s);                 /* +1；按 strlen 拷贝，不含结尾 '\0' */
id string_from_bytes(const char *bytes, size_t len);/* +1；允许内嵌 '\0' */
const char *string_cstr(id s);                      /* 借出内部 NUL 结尾缓冲区；s 变动或释放后失效 */
id null_object(void);                               /* Null 永生的单例，+0 */

/* 可选的 ISO C11 _Generic 糖宏（展开后仍调用上面的 C 原语） */
box(v);          /* 按 v 的静态类型选择 box_*（含 box_ptr），+1 */
unbox_as(T, obj);/* 按目标类型 T 选择对应的 unbox_*（T 为 void * 时选 unbox_ptr） */
```

- `box(v)` 与 `unbox_as(T, obj)` 是纯 C11 `_Generic` 糖宏（位于 `oop_value.h`），不引入编译器扩展，也不改变所有权或转换语义。两者支持的类型集合**严格一一对应**（外加别名到底层类型的 typedef，如 `size_t`、`int64_t`），共 12 种：`bool`、`short`/`unsigned short`、`int`/`unsigned int`、`long`/`unsigned long`、`long long`/`unsigned long long`、`float`、`double`、`void *`（对应 `box_ptr`/`unbox_ptr`）。
  - 字符串**不进入**自动装箱/拆箱宏：`string_from_cstr`/`string_from_bytes` 是拷贝构造（+1），而 `string_cstr` 是借出内部缓冲区视图（生命周期受修改/释放约束），两者不具备 `box_*`/`unbox_*` 那样的对称值语义，字符串显式走专用入口。窄整型 `char`/`signed char`/`unsigned char` 同样不进入宏（装箱升宽、拆箱窄化策略不对称），需要时显式强转或调 `box_int`/`box_uint`。
  - 未列出的类型（如 `long double`、`id` 对象、非 `void *` 的具体指针类型、`char *`）在**编译期**因 `_Generic` 无匹配分支而报错，不做隐式猜测。
  - `box(v)` 所有分支返回值都是 **+1**（与对应 `box_*` 一致），`v` 只求值一次（`_Generic` 控制表达式本身不求值）。注意 `NULL` 若展开为 `0` 会匹配 `int` 得到整数 `0`，若展开为 `((void *)0)` 则得到空地址 `Pointer`；对象空值应显式使用 `nil` 或 `null_object()`。
  - `unbox_as(T, obj)` 的转换规则、非 `Number`/`Pointer` 或 `nil` 的 abort 行为完全等同于所选 `unbox_*` 函数，`obj` 只求值一次。
- Number 内部存储三档：`KIND_SIGNED`（`long long`）、`KIND_UNSIGNED`（`unsigned long long`）、`KIND_DOUBLE`（`double`）。`box_bool` 存为有符号 0/1；`box_short/box_int/box_long/box_llong` 归有符号；无符号版本归无符号；`box_float` 转成 double 存，`box_double` 直接存，`box_long double` 不提供。
- 类型检查：`unbox_*` 接收非 Number（包括 nil）→ 终止并报告；`unbox_ptr` 接收非 Pointer（包括 nil）→ 终止；`string_cstr` 接收非 String（包括 nil）→ 终止。`box_ptr(NULL)` 是合法的 Pointer（装箱空指针），与 nil 不同。
- 拆箱转换规则（确定、不依赖 C 未定义行为）：
  - 整型结果在 `long long` / `unsigned long long` 之间按目标位宽取模截断（等价于对 2^N 取模后按目标补码解释）；`bool` 为值是否非零。
  - 浮点转整型：先向零取整；NaN 得 0；超出目标类型范围时钳到目标类型的最小/最大值。
  - 整型转浮点：按 C 的常规转换；`unbox_float` 再把 double 转 float。
- Number 的相等与哈希：
  - `isEqual:` 按**数学数值**比较：有符号与无符号比较时负数绝不相等；整数与 double 比较时，只在该 double 是有限值、无小数部分、且落在对应整数范围内时，才做精确整数比较（避免大整数被 double 舍入后误判相等）；NaN 不等于任何值（包括自身）；`-0.0` 等于 `0`。
  - `hash` 必须与相等一致：任何数学值相等的 Number 必须得到相同哈希。若 double 是整数值且落在 `long long` 或 `unsigned long long` 范围内，按对应整数哈希；其他 double 按其位模式混合；`-0.0` 归一到 0 的整数哈希。
- Pointer 的 `isEqual:` 按地址相等（只与 Pointer 比较；与 nil 比较为假）；`hash` 由地址混合；`description` 形如 `0x...`（NULL 可表示为 `0x0`）。
- Null 的 `isEqual:` 仅当对方是 Null 单例（同一个对象）时为真；`hash` 为固定常数；`description` 为 `"<Null>"`；`copy` 返回 self。

### 6.9 基础类方法清单

约定：下表未注明类方法的都是实例方法；所有方法返回对象，无返回值语义的返回 nil。参数若不是期望类型或为 nil（除非特别说明允许），实现直接终止并报告。方法内部需要“是否为某类实例”的判断时使用内核函数（不分配对象），不要通过 `send isKindOf:` 以免引入额外自动释放与池依赖。

#### 6.9.1 Object（根类；实例方法在 Object 类表，类方法在 ObjectMeta 类表）

类方法（`+`，实际存放在 `ObjectMeta`）：

| 选择器 | 语义 | 所有权 |
|---|---|---|
| `alloc` | 接收者为 Class；若不可分配（元类、ABSTRACT、INTERNAL）终止；未定型则先定型；分配并初始化实例（isa、refcount=1、字段为空），返回新实例 | +1 |
| `new` | `id o = send(self, sel("alloc")); return send(o, sel("init"));` | +1 |
| `class` | 返回 self（类对象自身） | +0 |
| `superclass` | 返回 `class_getSuperclass(self)` | +0 |

实例方法（`-`，在 Object 类表）：

| 选择器 | 语义 | 所有权 |
|---|---|---|
| `init` | 返回 self | +0 |
| `dealloc` | 按 6.6.2 第 4 步清理字段并释放内存；永生对象终止 | +0 |
| `retain` | `oop_retain_raw(self)`，返回 self | +0 |
| `release` | `oop_release_raw(self)`，返回 nil | +0 |
| `autorelease` | `oop_autorelease_add(self)`，返回 self | +0 |
| `retainCount` | 返回装箱的强引用计数；永生对象为 `UINT64_MAX`（autorelease 后返回） | +0 |
| `class` | 返回 `object_getClass(self)`（isa） | +0 |
| `superclass` | 返回 `class_getSuperclass(object_getClass(self))` | +0 |
| `isKindOf:` | 参数 Class；沿 `self` 的 isa 链查找是否等于参数；参数 nil 返回假；返回 Number 1/0（autorelease） | +0 |
| `isMemberOf:` | 参数 Class；返回 `object_getClass(self) == 参数` 的 Number 1/0（autorelease）；参数 nil 返回假 | +0 |
| `respondsToSelector:` | 参数 SEL；从 isa 链查方法；参数 nil 终止；返回 Number 1/0（autorelease） | +0 |
| `isEqual:` | 默认指针相等；参数 nil 为假；返回 Number 1/0（autorelease） | +0 |
| `hash` | 默认由对象地址混合得到，返回 Number（autorelease） | +0 |
| `description` | 返回新 String（autorelease）`"<类名: 0x地址>"` | +0 |
| `copy` | 默认终止：“copy not supported”；可复制子类必须重写 | +1（重写后） |

#### 6.9.2 Value（抽象）

- `ABSTRACT` 标志；不得直接 `alloc`。必须实现的选择器：`isEqual:`、`hash`、`copy`、`description`（在定型时检查具体子类在自己的类链上是否实现）。自身无方法实现。

#### 6.9.3 Number（Value 具体子类）

| 选择器 | 语义 | 所有权 |
|---|---|---|
| `isEqual:` | 按 6.8 的数学值规则与另一个 Number 比较；非 Number 或 nil 为假 | +0（autorelease 的 Number 1/0） |
| `hash` | 按 6.8 与相等一致的哈希 | +0 |
| `description` | 十进制字符串（整数无小数点；double 用能区分值的十进制表示，如 `%.17g`）；autorelease 的 String | +0 |
| `copy` | 返回 self 并 `oop_retain_raw(self)`（+1） | +1 |

#### 6.9.4 Pointer（Value 具体子类）

| 选择器 | 语义 | 所有权 |
|---|---|---|
| `isEqual:` | 与另一个 Pointer 比较地址；非 Pointer 或 nil 为假 | +0 |
| `hash` | 地址混合 | +0 |
| `description` | `0x...` 十六进制字符串（autorelease） | +0 |
| `copy` | 返回 self 并 retain（+1） | +1 |

#### 6.9.5 Null（Object 子类；`INTERNAL`）

- 类方法 `+null`：返回永生的 Null 单例（+0）。`oop_runtime_init` 结束前创建该单例并标记 IMMORTAL；`INTERNAL` 禁止 `alloc`。
- 实例方法：`isEqual:`（只有与自身相等时为真）、`hash`（固定常数）、`description`（`"<Null>"`，autorelease 的 String）、`copy`（返回 self，不增加引用计数——永生）。其余继承 Object（retain/release 对永生对象是空操作）。

#### 6.9.6 String（Object 子类，可变，字节串）

内部 C 数据（非 Property）：`char *bytes; size_t length; size_t capacity;`，始终保证 `bytes[length] == '\0'`。空串也有合法缓冲区。

构造入口：`send(send(String, sel("alloc")), sel("init"))` / `send(String, sel("new"))` 创建空串；`string_from_cstr`、`string_from_bytes` 返回新的 +1 String。`-init` 重写为初始化空缓冲区并返回 self。

| 选择器 | 语义 | 所有权 |
|---|---|---|
| `length` | 返回字节数（Number，autorelease） | +0 |
| `byteAt:` | 参数 Number 索引（必须是非负整数，转成无符号后 `< length`，否则终止）；返回 0..255 的 Number（autorelease） | +0 |
| `appendString:` | 参数必须是 String（非 nil）；把其字节追加到末尾（支持 `s == self` 自追加）；返回 nil | +0 |
| `isEqual:` | 与 String 逐字节比较；非 String 或 nil 为假；返回 Number 1/0（autorelease） | +0 |
| `hash` | 对字节做 FNV-1a 64 位哈希；返回 Number（autorelease） | +0 |
| `description` | 返回 self（借出） | +0 |
| `copy` | 返回独立的新 String 副本（+1） | +1 |
| `dealloc` | 释放字节缓冲区，然后 `sendSuper(..., sel("dealloc"), ...)` 调 Object 的 dealloc；`-dealloc` 由子类重写时同样遵循此模式 | +0 |

#### 6.9.7 Array（Object 子类，可变，有序）

内部 C 数据（非 Property）：`id *items; size_t count; size_t capacity;`（容量不够时翻倍扩容；起始容量可为 4 或 8；OOM 终止）。数组持有元素（add 时 retain，remove/替换/replaceAll/dealloc 时 release）。元素不得为 nil：要存“空”请存 Null 单例。

构造：`alloc`+`init`/`new` 得到空数组。

| 选择器 | 语义 | 所有权 |
|---|---|---|
| `init` | 初始化空数组，返回 self | +0 |
| `count` | 元素个数（Number，autorelease） | +0 |
| `objectAtIndex:` | 参数 Number 索引（非负整数且 `< count`，否则终止）；返回该元素（借出） | +0 |
| `addObject:` | 追加元素（retain）；参数 nil 终止；返回 nil | +0 |
| `replaceObjectAtIndex:withObject:` | `args[0]` 为 Number 索引，`args[1]` 为新元素（nil 终止）；先 retain 新元素，替换槽，release 旧元素；返回 nil | +0 |
| `removeObjectAtIndex:` | 删除并 release 该位置元素（后续元素前移）；越界终止；返回 nil | +0 |
| `removeAllObjects` | release 所有元素并清空；返回 nil | +0 |
| `containsObject:` | 参数 nil 终止；用各元素的 `isEqual:` 与参数比较；返回 Number 1/0（autorelease） | +0 |
| `isEqual:` | 参数为 Array 且 count 相同、逐元素 `isEqual:` 全为真；否则假；返回 Number（autorelease） | +0 |
| `hash` | 顺序相关：以 count 与各元素 hash 组合（如 `h = h*31 + elemHash`）；返回 Number（autorelease） | +0 |
| `description` | 形如 `[元素1, 元素2]`，元素用其 description（autorelease 的 String） | +0 |
| `copy` | 返回新的 Array，包含同样的元素并逐个 retain（+1） | +1 |
| `dealloc` | release 所有元素，`free(items)`，然后 `sendSuper(..., sel("dealloc"), ...)` | +0 |

#### 6.9.8 Dictionary（Object 子类，可变，哈希表）

内部 C 数据（非 Property）：哈希表（桶数组/开放寻址均可，实现自定，需支持删除与扩容；负载因子约 0.75；容量为 2 的幂；起始容量可为 8；删除可用墓碑标记或回移）。每个条目含 `uint64_t hash`、`id key`、`id value`。OOM 终止。

- 键要求：任何支持 `hash`、`isEqual:`、`copy` 的对象。插入时对键调用 `send(key, sel("copy"))` 得到 +1 的独立键副本并保存，因此调用方之后修改原键不影响字典；键为 nil 终止（不自动装箱）。
- 值：插入时 retain；不得为 nil（要存“空”用 Null 单例）；查询不到返回 nil。
- 哈希计算：`send(key, sel("hash"))` 得到 Number，`unbox_ullong` 取 64 位值；键比较：哈希相同后用 `send(existingKey, sel("isEqual:"), key)` 判断。

构造：`alloc`+`init`/`new` 得到空字典。

| 选择器 | 语义 | 所有权 |
|---|---|---|
| `init` | 初始化空字典，返回 self | +0 |
| `count` | 键值对个数（Number，autorelease） | +0 |
| `objectForKey:` | 参数键；键为 nil 返回 nil；找到返回值（借出），否则 nil | +0 |
| `setObject:forKey:` | `args[0]` 值（非 nil），`args[1]` 键（非 nil）；键不存在时：copy 键（+1）、retain 值并插入；键已存在（isEqual:）时：先 retain 新值，再 release 旧值（同一对象重复设置也安全），替换值并保留原键，新 copy 的键被释放；返回 nil | +0 |
| `removeObjectForKey:` | 键为 nil 直接返回 nil；找到则 release 键和值并删除条目；返回 nil | +0 |
| `removeAllObjects` | release 所有键和值并清空；返回 nil | +0 |
| `allKeys` | 返回新的 Array，包含所有键（Array retain 键），调用方以 +0 借出（方法内部 autorelease 该 Array） | +0 |
| `isEqual:` | 参数为 Dictionary，count 相同，且对 self 每个键在参数中能查到且值 `isEqual:` 为真；否则假；返回 Number（autorelease） | +0 |
| `hash` | 顺序无关：对所有条目的 `keyHash` 与 `valueHash` 做对称组合（如 XOR 或相加）；返回 Number（autorelease） | +0 |
| `description` | 形如 `{ 键 = 值; ... }`（autorelease 的 String） | +0 |
| `copy` | 返回独立的新 Dictionary：可 retain 原键（键在插入时已是私有副本）并 retain 值（+1） | +1 |
| `dealloc` | release 所有键和值，释放哈希表，然后 `sendSuper(..., sel("dealloc"), ...)` | +0 |

#### 6.9.9 AutoreleasePool（Object 子类）

内部 C 数据见 6.6.4。

| 选择器 | 语义 | 所有权 |
|---|---|---|
| `init` | 压入池栈并置 active；重复 init 终止；返回 self | +0 |
| `drain` | 按 6.6.4 的步骤弹栈、release 池中对象、释放池自身；返回 nil | +0 |
| `retain` / `release` / `autorelease` | 终止并报告“池只能由 init 压栈、drain 结束” | — |
| `dealloc` | 若 active 仍为 1 终止；释放 objects 数组（应为空）与对象内存 | +0 |

#### 6.9.10 Selector / Method / Property 描述类

- 三个类分别是 `SelectorClass`、`MethodClass`、`PropertyClass` 全局类对象，均继承 Object，`INTERNAL`；其实例永生，内核用内部函数直接创建（不通过 `alloc`）。
- 实例继承 Object 的默认 `isEqual:`（指针相等）、`hash`（地址）、`description`、`class` 等方法；`retain`/`release` 为空操作；`dealloc` 终止。
- 第一版不要求给这三个类定义额外的实例方法（查询走 6.4 的 C API 即可）；它们仍具有完整的类对象与元类结构，可正常接收 `send`。

### 6.10 错误处理与 nil 规则

- 运行时致命错误统一通过内部 `oop_fatal(const char *fmt, ...)`：向 `stderr` 输出 `oop: <消息>\n`，然后 `abort()`。至少覆盖：
  - 找不到选择器（含接收者类名和选择器名）；`sendSuper` 无父类实现。
  - `alloc` 目标为元类、ABSTRACT 或 INTERNAL 类；`class_addProperty` 在定型后调用、重名、非法名字、非法属性位；`class_addMethod` 在自身类表重复；类名重复；非法 `superclass`。
  - 自动释放池：无活跃池时 `autorelease`；drain 非栈顶/未初始化/重复 init；对池调用 retain/release/autorelease 或未 drain 就进入 dealloc。
  - 引用计数：对 count 为 0 的对象 retain 或 release；对永生对象发 `dealloc`。
  - 基础类方法：参数类型错误、索引越界、禁止的 nil、数值转换时发现非 Number/Pointer、String 非 String 等。
  - 内存分配失败；内部不变量被破坏。
- `nil` 规则：
  - 接收者为 nil：`send`/`sendSuper` 直接返回 nil，不做任何查找和参数处理（`send(nil, 任意选择器, ...)` 都合法）。
  - 作为参数：允许 nil 的地方只有：属性 setter（nil 表示清空/清除弱链接）、`objectForKey:`（返回 nil）、`isEqual:`（返回假）、`isKindOf:`/`isMemberOf:`（返回假）、`removeObjectForKey:`（无操作）、`copy` 属性 setter 内部对 nil 的 `send`（返回 nil）。其余基础类方法收到 nil 或类型不符的参数一律终止并报告，而不是静默忽略。
- 没有异常机制、没有错误对象、没有可恢复错误；学习与调试以第一现场终止为优先。

### 6.11 初始化与启动顺序

- 公开入口 `oop_runtime_init()` 幂等；除它之外，`send`、`sendSuper`、`sel_registerName`、`class_create`、`box_*`、`string_from_*`、`null_object` 等公开入口在检测到未初始化时会先调用它（内部直接调用，不递归）。
- 启动时内核手工完成（内置类允许手工打底）：
  1. 创建 ObjectMeta 的原始类对象：设置 `isa = 自己`、`superclass = nil`（稍后填 Object）、`INTERNAL` 不需要（它是 METACLASS）、`FINALIZED`、`IMMORTAL`。
  2. 创建 Object 类对象：`isa = ObjectMeta`、`superclass = nil`、`FINALIZED`、`IMMORTAL`；把 `ObjectMeta->superclass = Object`。
  3. 创建其余内置类（Value、Number、Pointer、Null、String、Array、Dictionary、AutoreleasePool、Selector、Method、Property），各自自动获得元类；按 6.2 设置好类之间关系与标志；手工安装方法表、设置 `instance_size`、装好抽象类和必须实现清单。
  4. 预先驻留内置方法用到的选择器（如 `alloc`、`init`、`new`、`class`、`superclass`、`retain`、`release`、`autorelease`、`retainCount`、`dealloc`、`copy`、`isEqual:`、`hash`、`description` 等）。
  5. 创建 Null 单例（直接按 Null 的 `instance_size` 分配，设 isa、IMMORTAL，refcount 任意）。
  6. 安装所有内置方法（ObjectMeta 上的类方法、各实例类上的实例方法），然后定型 Value（抽象）、Number、Pointer 等需要检查的类；内置类的 `instance_size` 已在安装时直接设好，`class_finalize` 对无属性的内置类保持该大小不变（或内核在设置 `instance_size` 后已标记 `FINALIZED`，只对用户类走自动布局计算）。
  7. 置全局 `initialized = 1`。
- 内置类对象全局变量在 `oop_runtime_init()` 返回后有效；在此之前只有 `oop_runtime_init` 本身可以安全调用。

### 6.12 内部实现约束与细节（实现阶段可自定）

- 哈希混合函数：自选高质量 64 位混合（如 splitmix64/FNV-1a）即可，只需满足“相等对象哈希相同”与基本分布。
- 动态数组/哈希表的起始容量、扩容倍数、删除策略（墓碑或回移）、负载因子细节由实现自定，但语义必须符合 6.9.7/6.9.8。
- String 容量增长策略自定；必须始终维持末尾 `'\0'`；`string_cstr` 返回的指针在下一次修改或释放前有效。
- 内部源文件如何拆分、内部结构体命名、诊断文本的具体措辞自定；诊断必须包含足够定位信息（如类名/选择器名）。
- 测试可以按需增加只读 introspection 的内部/公开辅助函数，但不得破坏 6.4 的 API 约定。
- 除 `send`/`sendSuper` 的可变参数外不使用任何编译器扩展；`##__VA_ARGS__` 与 `__VA_OPT__` 均不使用。核心伞头 `<oop/oop.h>` 的公开宏仍仅限展开到既有 C 原语的薄糖宏（`nil`、`sel`，以及使用 ISO C11 `_Generic` 的 `box`/`unbox_as`）。唯一授权的宏糖扩展是独立可选头 `<oop_sugar/oop_sugar.h>`（设计见 `docs/superpowers/specs/2027-01-01-oop-sugar-design.md`），它额外提供 33 个薄糖宏（含少量内部 `static inline` 助手、零可变参数宏、不使用 `__VA_ARGS__`/`##__VA_ARGS__`/`__VA_OPT__`），核心实现（`src/core/`、`src/stdlib/`、`liboop` 与 `<oop/oop.h>`）不依赖、不包含任何宏糖。

## 7. 项目结构、构建与测试

建议结构（实现计划可细化，但保持此形状）：

```
include/oop/oop.h          # 唯一公开伞头（包含同目录 oop_*.h 领域子头）
include/oop/oop_*.h        # 公开声明按领域拆分的子头（types/class/method/property/message/value）
src/oop_internal.h         # 私有结构体与内部函数声明（core 与 stdlib 共享）
src/core/runtime.c         # 初始化、驻留表、类/元类/方法/属性、finalize、查找
src/core/send.c            # send / sendSuper
src/core/object.c          # Object、ObjectMeta 的方法、alloc/init、引用计数、dealloc、weak
src/core/autorelease_pool.c
src/stdlib/boxing.c        # Number 装箱拆箱与数值规则
src/stdlib/number.c / pointer.c / null.c
src/stdlib/string.c / array.c / dictionary.c
tests/...                  # 单元测试（一个或多个可执行文件，用 CTest 注册）
examples/person_core_demo.c    # 纯核心完整示例（oop_demo_core）
examples/person_sugar_demo.c    # 镜像糖版完整示例（oop_demo_sugar）
CMakeLists.txt
```

- 构建：静态库目标 `oop`；测试可执行文件链接 `oop`；两个示例目标 `oop_demo_core` 与 `oop_demo_sugar` 均链接 `oop` 并注册进 CTest。C 标准 11，扩展关闭；对本项目自己的编译单元加 `-Wall -Wextra -Wpedantic -Werror`（GCC/Clang）或等效选项。
- 测试：不引入第三方框架，用小型 `TEST_ASSERT` 风格宏和按测试函数注册的简单驱动即可。**每个测试用例**应自行建立并 drain 一个顶层 autorelease pool（或由驱动统一建立），以满足“返回 +0 新对象的方法需要活跃池”的规则。测试类名应唯一（类对象永生，不会在测试间清理）。
- 会触发 `abort` 的契约路径：能用普通断言覆盖的走普通断言；需要在测试里验证终止行为的，可用子进程方式（父进程重新执行测试程序并带上用例名/环境变量，检查退出码与 stderr），但不是强制要求覆盖所有终止路径。
- 示例（纯核心版 `person_core_demo.c` 与糖版 `person_sugar_demo.c` 组成逐节镜像，均链接 `oop`）至少演示：运行时创建 `Person` 类（`class_create` → 加多个属性 → 加实例方法与类方法 → `class_finalize`）；创建实例并设置 strong/weak/copy 字段；调用实例方法与类方法；`super` 调用；weak 字段在目标释放后自动变 nil；嵌套 autorelease pool；Number 装箱拆箱；String、Array、Dictionary、Null 的使用；MRC 的 retain/release/autorelease 与 `dealloc` 调用顺序。示例运行结束不应依赖进程退出回收，而应显式释放自己拥有的对象。

## 8. 完成定义（第一版）

满足以下全部条件即视为第一版完成：

1. `include/oop/oop.h` 与实现源码按第 6 节全部实现，GCC 严格选项零警告通过。
2. 第 4 节所有选定的运行时行为可用：类/元类图与继承、`send`/`sendSuper`、选择器驻留、方法运行时增改、Property 自动访问器与定型检查、所有权标志、MRC/weak/autorelease/池、装箱拆箱、全部基础类方法。
3. 单元测试覆盖（至少）：
   - 类/元类/父类/父元类链和 `class`/`superclass`/`isKindOf:`/`isMemberOf:`/`respondsToSelector:`；
   - 选择器驻留、冒号数（arity）、方法查找与继承、类方法的元类链继承；
   - `super` 派发（实例方法与类方法）；
   - 运行时加属性（strong/weak/copy/assign 的 getter/setter 行为，weak 目标销毁后自动 nil，holder 销毁时解除链接，copy 属性设置时调用 copy）、定型后加属性终止（可用子进程验证）、定型后加/替换方法立即生效；
   - 返回值所有权：家族命名推导、显式覆盖、`method_returnsOwned` 查询；`alloc/new/copy` 的 +1 与普通方法的 +0；把 +1 对象传给 strong/copy setter 或容器后，调用者仍须释放自己那份 +1（setter/容器持有的是它们自己 retain/copy 的一份）；
   - MRC：retain/release/retainCount、到 0 触发 dealloc、strong/copy 字段自动释放、子类 dealloc 通过 `super` 正确释放、永生对象 retain/release 无效；
   - autorelease 池：嵌套、drain 顺序、drain 内触发 dealloc、dealloc 中 autorelease 进外层池、无池时 autorelease 终止（子进程验证）、池只能 drain 结束；
   - 装箱拆箱：所有数值类型往返、`1 == 1.0` 且哈希相同、大整数与 double 比较、NaN/`-0.0`、溢出转换、Pointer、Null 单例与 Null 进容器；
   - String：字节与内嵌 `'\0'`、length/byteAt:/appendString:/自追加、相等/哈希、copy 独立性、string_cstr；
   - Array：增删改查、元素 retain/release、越界终止（子进程验证可选）、contains/isEqual/hash/copy；
   - Dictionary：插入/查询/替换/删除、同一个值对象对同一个键重复 `setObject:forKey:`（retain 新值在 release 旧值之前，不触发过度释放）、键 copy 隔离（改原键不影响查找）、allKeys、isEqual/hash/copy、Null 作为值、nil 值终止（可选子进程）；
   - 用户类完整组装（类似 Person）与完整示例程序。
4. `examples/person_core_demo.c`（`oop_demo_core`）与 `examples/person_sugar_demo.c`（`oop_demo_sugar`）均可构建并运行，输出演示第 7 节列出的全部内容，且两者运行输出（`0x...` 地址归一化后）保持一致。
5. 无第三方依赖，无编译器扩展（`-Wpedantic -Werror` 验证），无平台 API。

## 9. 留给实现阶段的小决定

以下不影响本次已确认的架构，由实现者在计划/编码阶段自行拍板，并写进代码与测试：

- 内部文件如何细分、内部类型与辅助函数命名。
- 哈希混合常数、动态数组与哈希表的起始容量/扩容倍数/删除算法。
- String 的容量增长策略与 `description` 的具体打印格式（只需稳定、可读）。
- 测试驱动与用例文件的具体组织；是否为终止路径编写子进程测试。
- 诊断字符串的具体措辞（需含类名/选择器名等定位信息）。
- 是否添加纯内部只读 introspection 辅助接口（不影响公开 API）。
