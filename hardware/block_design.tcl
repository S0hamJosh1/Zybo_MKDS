# RasterIX EF / AXI DMA architecture adapted from upstream Arty Z7 design.
# GPL-3.0-or-later; upstream copyright ToNi3141. Board-specific PS configuration
# comes exclusively from Digilent's Zybo preset, never from the Arty DDR settings.
create_bd_design system
proc ip {name vlnv properties} {
    set obj [create_bd_cell -type ip -vlnv $vlnv $name]
    if {[llength $properties]} {set_property -dict $properties $obj}
    return $obj
}
proc wire {args} {
    set pins {}
    foreach path $args {lappend pins [get_bd_pins $path]}
    connect_bd_net {*}$pins
}
proc bus {a b} {connect_bd_intf_net [get_bd_intf_pins $a] [get_bd_intf_pins $b]}
set ps [ip processing_system7_0 xilinx.com:ip:processing_system7:5.5 {}]
apply_bd_automation -rule xilinx.com:bd_rule:processing_system7 -config {make_external "FIXED_IO, DDR" apply_board_preset "1" Master "Disable" Slave "Disable"} $ps
set_property -dict [list CONFIG.PCW_USE_M_AXI_GP0 1 CONFIG.PCW_USE_S_AXI_HP0 1 \
    CONFIG.PCW_USE_S_AXI_HP1 1 CONFIG.PCW_USE_S_AXI_HP2 1 CONFIG.PCW_USE_S_AXI_HP3 0 \
    CONFIG.PCW_S_AXI_HP0_DATA_WIDTH 64 CONFIG.PCW_S_AXI_HP1_DATA_WIDTH 32 CONFIG.PCW_S_AXI_HP2_DATA_WIDTH 64 \
    CONFIG.PCW_USE_FABRIC_INTERRUPT 1 CONFIG.PCW_IRQ_F2P_INTR 1 \
    CONFIG.PCW_EN_CLK0_PORT 1 CONFIG.PCW_FPGA0_PERIPHERAL_FREQMHZ $cfg(logic_mhz)] $ps
set gpu [create_bd_cell -type module -reference RasterIX RasterIX_0]
set_property -dict [list CONFIG.VARIANT ef CONFIG.DATA_WIDTH 64 CONFIG.STRB_WIDTH 8 CONFIG.ID_WIDTH 6 \
    CONFIG.TMU_COUNT $cfg(rix_texture_units) CONFIG.ENABLE_TEXTURE_CACHE 1 \
    CONFIG.TEXTURE_CACHE_SIZE $cfg(rix_texture_cache_bytes) CONFIG.TEXTURE_PAGE_SIZE $cfg(rix_texture_page_bytes) \
    CONFIG.TEXTURE_BUFFER_MAX_TEXTURE_SIZE $cfg(rix_texture_size) \
    CONFIG.ENABLE_MIPMAPPING $cfg(rix_mipmapping) CONFIG.ENABLE_TEXTURE_FILTERING $cfg(rix_filtering) \
    CONFIG.ENABLE_FOG $cfg(rix_fog) CONFIG.ENABLE_STENCIL_BUFFER $cfg(rix_stencil) \
    CONFIG.ENABLE_DEPTH_BUFFER 1 CONFIG.ENABLE_RASTERIZER_FLOAT_INTERPOLATION 0 \
    CONFIG.RASTERIZER_FIXPOINT_PRECISION $cfg(rix_fixed_precision)] $gpu
set dvi [create_bd_cell -type module -reference ZyboDvi Dvi_0]
set_property -dict [list CONFIG.FB_ADDR_DEFAULT $cfg(scanout) CONFIG.VIDEO_WIDTH $cfg(width) CONFIG.VIDEO_HEIGHT $cfg(height)] $dvi
create_bd_cell -type module -reference FrameSwapCdc swap_cdc
ip axi_dma_0 xilinx.com:ip:axi_dma:7.1 [list CONFIG.c_include_sg 0 CONFIG.c_include_mm2s 1 \
    CONFIG.c_include_s2mm 1 CONFIG.c_single_interface 1 CONFIG.c_m_axi_mm2s_data_width 64 \
    CONFIG.c_m_axi_s2mm_data_width 64 CONFIG.c_m_axis_mm2s_tdata_width 32 \
    CONFIG.c_s_axis_s2mm_tdata_width 32 CONFIG.c_sg_length_width 26 \
    CONFIG.c_mm2s_burst_size 16 CONFIG.c_s2mm_burst_size 16]
ip axi_gpio_0 xilinx.com:ip:axi_gpio:2.0 [list CONFIG.C_GPIO_WIDTH 12 CONFIG.C_ALL_INPUTS 1 CONFIG.C_IS_DUAL 0]
create_bd_cell -type module -reference InputSynchronizer inputs_sync
ip ps_axi xilinx.com:ip:axi_interconnect:2.1 [list CONFIG.NUM_MI 2]
foreach {name width} {gpu_to_ps 64 display_to_ps 32 dma_to_ps 64} {
    ip $name xilinx.com:ip:axi_protocol_converter:2.1 [list CONFIG.DATA_WIDTH $width CONFIG.TRANSLATION_MODE 0]
}
ip video_clock xilinx.com:ip:clk_wiz:6.0 [list CONFIG.PRIM_IN_FREQ $cfg(logic_mhz) \
    CONFIG.CLKOUT1_REQUESTED_OUT_FREQ $cfg(pixel_mhz) CONFIG.CLKOUT2_USED true \
    CONFIG.CLKOUT2_REQUESTED_OUT_FREQ $cfg(serial_mhz) CONFIG.NUM_OUT_CLKS 2 CONFIG.USE_RESET false]
ip logic_reset xilinx.com:ip:proc_sys_reset:5.0 [list CONFIG.C_EXT_RESET_HIGH 0]
ip video_reset xilinx.com:ip:proc_sys_reset:5.0 [list CONFIG.C_EXT_RESET_HIGH 0]
ip irq_concat xilinx.com:ip:xlconcat:2.1 [list CONFIG.NUM_PORTS 2]
ip const_one xilinx.com:ip:xlconstant:1.1 [list CONFIG.CONST_VAL 1 CONFIG.CONST_WIDTH 1]
bus processing_system7_0/M_AXI_GP0 ps_axi/S00_AXI
bus ps_axi/M00_AXI axi_dma_0/S_AXI_LITE
bus ps_axi/M01_AXI axi_gpio_0/S_AXI
bus axi_dma_0/M_AXIS_MM2S RasterIX_0/s_cmd_axis
bus RasterIX_0/m_cmd_resp_axis axi_dma_0/S_AXIS_S2MM
bus RasterIX_0/m_axi gpu_to_ps/S_AXI
bus gpu_to_ps/M_AXI processing_system7_0/S_AXI_HP0
bus Dvi_0/m_mem_axi display_to_ps/S_AXI
bus display_to_ps/M_AXI processing_system7_0/S_AXI_HP1
bus axi_dma_0/M_AXI dma_to_ps/S_AXI
bus dma_to_ps/M_AXI processing_system7_0/S_AXI_HP2
wire processing_system7_0/FCLK_CLK0 RasterIX_0/aclk axi_dma_0/s_axi_lite_aclk \
    axi_dma_0/m_axi_mm2s_aclk axi_dma_0/m_axi_s2mm_aclk axi_gpio_0/s_axi_aclk \
    ps_axi/ACLK ps_axi/S00_ACLK ps_axi/M00_ACLK ps_axi/M01_ACLK \
    gpu_to_ps/aclk dma_to_ps/aclk processing_system7_0/M_AXI_GP0_ACLK \
    processing_system7_0/S_AXI_HP0_ACLK processing_system7_0/S_AXI_HP2_ACLK \
    logic_reset/slowest_sync_clk video_clock/clk_in1 swap_cdc/src_clk inputs_sync/clk Dvi_0/aclkLogic
wire processing_system7_0/FCLK_RESET0_N logic_reset/ext_reset_in video_reset/ext_reset_in
wire const_one/dout logic_reset/dcm_locked
wire logic_reset/peripheral_aresetn RasterIX_0/resetn axi_dma_0/axi_resetn axi_gpio_0/s_axi_aresetn \
    ps_axi/ARESETN ps_axi/S00_ARESETN ps_axi/M00_ARESETN ps_axi/M01_ARESETN \
    gpu_to_ps/aresetn dma_to_ps/aresetn swap_cdc/src_resetn inputs_sync/resetn
wire video_clock/clk_out1 Dvi_0/aclk display_to_ps/aclk processing_system7_0/S_AXI_HP1_ACLK \
    video_reset/slowest_sync_clk swap_cdc/dst_clk
wire video_clock/clk_out2 Dvi_0/aclk5x
wire video_clock/locked video_reset/dcm_locked
wire video_reset/peripheral_aresetn Dvi_0/resetn display_to_ps/aresetn swap_cdc/dst_resetn
wire RasterIX_0/swap_fb swap_cdc/src_swap
wire RasterIX_0/swap_fb_enable_vsync swap_cdc/src_vsync
wire RasterIX_0/fb_addr swap_cdc/src_address
wire RasterIX_0/fb_swapped swap_cdc/src_swapped
wire swap_cdc/dst_swap Dvi_0/swap
wire swap_cdc/dst_vsync Dvi_0/enable_vsync
wire swap_cdc/dst_address Dvi_0/fbAddr
wire Dvi_0/swapped swap_cdc/dst_swapped
wire axi_dma_0/mm2s_introut irq_concat/In0
wire axi_dma_0/s2mm_introut irq_concat/In1
wire irq_concat/dout processing_system7_0/IRQ_F2P
set keys [create_bd_port -dir I -from 11 -to 0 controls]
connect_bd_net $keys [get_bd_pins inputs_sync/raw]
wire inputs_sync/synced axi_gpio_0/gpio_io_i
set eth [create_bd_port -dir O eth_rst_b]
connect_bd_net $eth [get_bd_pins logic_reset/peripheral_aresetn]
foreach {channel signal} {r red g green b blue clk clock} {
    ip tmds_$channel xilinx.com:ip:util_ds_buf:2.2 [list CONFIG.C_BUF_TYPE OBUFDS]
    wire Dvi_0/dvi_$signal tmds_$channel/OBUF_IN
    foreach {suffix pin} {p OBUF_DS_P n OBUF_DS_N} {
        set p [create_bd_port -dir O -from 0 -to 0 hdmi_tx_${channel}_${suffix}]
        connect_bd_net $p [get_bd_pins tmds_$channel/$pin]
    }
}
foreach {i signal} {0 perfRasterizerStall 1 perfTriangleRendering 2 perfBusy 3 idle} {
    set p [create_bd_port -dir O led$i]
    connect_bd_net $p [get_bd_pins RasterIX_0/$signal]
}
foreach {master hp} {RasterIX_0/m_axi 0 Dvi_0/m_mem_axi 1 axi_dma_0/Data 2} {
    assign_bd_address -offset 0x00000000 -range 0x40000000 -target_address_space [get_bd_addr_spaces $master] \
        [get_bd_addr_segs processing_system7_0/S_AXI_HP${hp}/HP${hp}_DDR_LOWOCM] -force
}
assign_bd_address -offset $cfg(dma_addr) -range 0x10000 -target_address_space [get_bd_addr_spaces processing_system7_0/Data] [get_bd_addr_segs axi_dma_0/S_AXI_LITE/Reg] -force
assign_bd_address -offset $cfg(gpio_addr) -range 0x10000 -target_address_space [get_bd_addr_spaces processing_system7_0/Data] [get_bd_addr_segs axi_gpio_0/S_AXI/Reg] -force
