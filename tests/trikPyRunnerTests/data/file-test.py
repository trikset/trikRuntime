script.removeFile("test.txt")
x = 239
script.writeToFile("test.txt", x)
lines = script.readAll("test.txt")
y = int(lines[0])

assert y == 239