TERMS=/dev/ttyUSB1 /dev/ttyUSB0 

libs: 
	  (cd LIBFEMTORV32; make clean all) # Compile hardware support lib
	  (cd LIBFEMTOC; make clean all) # Compile hardware support lib
	  (cd CRT;          make clean all) # Compile C runtime for baremetal
	  @echo ==== Generated femtorv32 libs.

terminal:
	  for i in $(TERMS); do picocom -b 115200 $$i --imap lfcrlf,crcrlf --omap delbs,crlf --send-cmd "ascii-xfr -s -l 30 -n"; done
