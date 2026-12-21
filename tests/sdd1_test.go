package rom

import "testing"

func TestSDD1Windows(t *testing.T) {
	image := make(Image, 1<<22)
	h := image[0x7fc0:]
	h[0x15], h[0x16], h[0x17] = 0x32, 0x43, 12
	h[0x1c], h[0x1d], h[0x3d] = 0xff, 0xff, 0xff
	if image.Chip() != "sdd1" || image.ValidateMapping() != nil || len(image.PhysicalBanks()) != 64 {
		t.Fatal("expected S-DD1 cartridge with 64 linear banks")
	}
	for pc, want := range map[uint32]int{
		0x00ff90: 0x7f90, 0x808000: 0, 0xbfb16b: 0x1fb16b,
		0xc00000: 0, 0xc08000: 0x8000, 0xda1c01: 0x1a1c01, 0xffffff: 0x3fffff,
	} {
		b, a := byte(pc>>16), uint16(pc)
		got, err := image.Offset(b, a)
		window, ok := image.Window(b)
		if err != nil || got != want || !ok || !window.Contains(a) || &window.Data[a-window.Start] != &image[want] {
			t.Errorf("%06X got %X, want %X (%v)", pc, got, want, err)
		}
	}
	for _, pc := range []uint32{0x004800, 0xbf2140, 0x7e8000, 0x7fffff} {
		if image.IsROM(byte(pc>>16), uint16(pc)) {
			t.Errorf("%06X should not read ROM", pc)
		}
	}
	h[0x16] = 0x45
	if image.Mapper() == SDD1 || image.ValidateMapping() == nil {
		t.Fatal("accepted an untested board with SRAM")
	}
}
