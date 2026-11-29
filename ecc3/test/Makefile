all : test

CFLAGS := -I../../colorchord2/rawdraw -g -Wall -Wextra

test : test.c
	gcc $(CFLAGS) -o $@ $^ -lX11 -lpulse -lm -lGL

clean :
	rm -rf *.o *~ test

