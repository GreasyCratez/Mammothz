def pname(page):
    return page[0].lower() + ("" if not page[2] else str(page[2]))
