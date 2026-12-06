import unittest
from thumb_timing import Timing
from thumb_core import ThumbCore, Z, C, V, N

class TimingTests(unittest.TestCase):
    def setUp(self):
        self.regs=[0]*16
        self.t=Timing(flash_fetch=0,flash_data=0)
    def cost(self,h,flags=0,h2=0,size=2):
        return self.t.cost(0x20000000,h,h2,size,self.regs.__getitem__,flags)[0]
    def test_branch_taken_not_taken(self):
        self.assertEqual(self.cost(0xd100,Z),1)
        self.assertEqual(self.cost(0xd100,0),2)
        self.assertEqual(self.cost(0xe000),2)
        self.assertEqual(self.cost(0xf000,h2=0xf800,size=4),2)
    def test_memory_interfaces(self):
        for address,cost in [(0x20000000,2),(0x40000000,3),(0x50000000,1)]:
            self.regs[1]=address
            self.assertEqual(self.cost(0x6808),cost) # LDR r0,[r1]
            self.assertEqual(self.cost(0x6008),cost) # STR r0,[r1]
    def test_register_lists(self):
        self.assertEqual(self.cost(0xb510),3) # PUSH r4,lr: 1+2
        self.assertEqual(self.cost(0xbd10),5) # POP r4,pc: 3+2
        self.assertEqual(self.cost(0xc903),3) # LDMIA r1!,{r0,r1}
    def test_system_registers(self):
        self.assertEqual(self.cost(0xf3ef,h2=0x8010,size=4),3)
        self.assertEqual(self.cost(0xf380,h2=0x8810,size=4),3)
    def test_invalid_configuration(self):
        with self.assertRaises(ValueError):Timing(apb_read=-1)
        with self.assertRaises(ValueError):Timing(timer_phase=8)

class ThumbTests(unittest.TestCase):
    def setUp(self):
        self.core=ThumbCore(lambda *args:None,lambda *args:0,lambda *args:None)
        self.core.map(0x20000000,0x1000)
    def run_code(self,code):
        self.core.mem_write(0x20000000,bytes.fromhex(code))
        self.core.run(0x20000000,0x20000000+len(bytes.fromhex(code)))
    def test_loop(self):
        # movs r0,#3; movs r1,#0; adds r1,#1; subs r0,#1; bne loop
        self.run_code('0320002101310138fcd1')
        self.assertEqual(self.core.r[1],3)
        self.assertEqual(self.core.r[0],0)
        self.assertTrue(self.core.flags&Z)
    def test_flags(self):
        self.assertEqual(self.core.add(0xffffffff,1),0)
        self.assertEqual(self.core.flags&(C|Z),C|Z)
        self.assertEqual(self.core.add(0x7fffffff,1),0x80000000)
        self.assertEqual(self.core.flags&(N|V),N|V)
    def test_unknown_instruction(self):
        with self.assertRaises(NotImplementedError):self.run_code('00de')

if __name__=='__main__':unittest.main()
