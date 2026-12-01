package car

Car :: struct ->
    speed: Int

make :: proc() Car ->
    return Car { speed = 0 }
