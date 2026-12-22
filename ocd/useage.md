# openocd CFG文件说明

工程默认自动引用`{workspaceRoot}/ocd/ocd.cfg`。

每一个人的调试器配置不一定一样，
为了防止Git提交互相覆盖，ocd.cfg在.gitignore中，不要把它去掉。
并且工程模板复制完成后需要先配置ocd.cfg，
按照下面的教程就可以快速拼出对应的cfg文件。

# 编写自己的cfg文件

请严格按照下面的顺序来编写。错误的顺序可能会导致openocd停止工作！

## 1.指定调试器

请不要修改下面没有加注释的东西，直接复制过去就行了，
除非你知道你在干什么！

时钟速度一般不要超过4000

### CMSIS_DAP

```
source [find interface/cmsis-dap.cfg]
#时钟速度
adapter speed 1000
```

### CMSIS_DAP(TCP)

这个是战未来的，目前可能用不到。

```
adapter driver cmsis-dap
cmsis-dap backend tcp
#调试器IP地址
adapter remote 192.168.1.107 
#时钟速度
adapter speed 1000 
```

### ST-Link

```
source [find interface/stlink.cfg]
#时钟速度
adapter speed 1000 
```

### JLink

```
source [find interface/jlink.cfg]
transport select swd
#时钟速度
adapter speed 4000 
```

## 2.指定MCU

从下面的MCU里面挑一个放在上面调试器的下面。
**不要犯唐全部放进去了！！！**

这些MCU为队内可能会用到的，会随着队内MCU使用情况扩展。

```
source [find target/stm32f1x.cfg]
source [find target/stm32f4x.cfg]
source [find target/stm32g4x.cfg]
source [find target/stm32h7x.cfg]
```