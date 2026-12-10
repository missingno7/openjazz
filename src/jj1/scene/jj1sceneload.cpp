
/**
 *
 * @file jj1sceneload.cpp
 *
 * Part of the OpenJazz project
 *
 * @par History:
 * - 23rd August 2005: Created scene.c
 * - 3rd February 2009: Created scene.h from parts of scene.c
 * - 3rd February 2009: Renamed scene.c to scene.cpp
 * - 27th March 2010: Created sceneload.cpp from parts of scene.cpp
 * - 1st August 2012: Renamed sceneload.cpp to jj1sceneload.cpp
 *
 * @par Licence:
 * Copyright (c) 2005-2012 AJ Thomson
 * Copyright (c) 2015-2024 Carsten Teibes
 *
 * OpenJazz is distributed under the terms of
 * the GNU General Public License, version 2.0
 *
 * @par Description:
 * Deals with the decoding of cutscene images and animations.
 *
 */


#include "jj1scene.h"

#include "io/log.h"
#include "io/sound.h"
#include "util.h"

#include <algorithm>
#include <cstring>


namespace {

constexpr int PIXELS = SW * SH;

/// Start of the data in an animation
constexpr int tag (char first, char second) { return first | (second << 8); }

/// Compressed data
class Reader {

	private:
		const std::vector<unsigned char>& data;
		size_t                            position = 0;

	public:
		explicit Reader (const std::vector<unsigned char>& newData): data(newData) {}

		bool atEnd () const { return position >= data.size(); }
		int getByte () { return atEnd()? 0: data[position++]; }
		int getShort () { const int low = getByte(); return low | (getByte() << 8); }

};


/// Picture that is being decompressed. What is outside of it, is ignored.
class Writer {

	private:
		unsigned char* pixels;
		int            size;
		int            position;

	public:
		Writer (void* newPixels, int newSize, int start):
			pixels(static_cast<unsigned char*>(newPixels)), size(newSize), position(start) {}

		bool atEnd () const { return position >= size; }
		int getPosition () const { return position; }
		void skip (int count) { position += count; }
		int above () const { return (position >= SW) && !atEnd()? pixels[position - SW]: 0; }

		void put (int value) {

			if ((position >= 0) && !atEnd()) pixels[position] = value;

			position++;

		}

		void fill (int value, int count) { while (count-- > 0) put(value); }
		void copy (Reader& reader, int count) { while (count-- > 0) put(reader.getByte()); }
		void copyAbove (int count) { while (count-- > 0) put(above()); }

};


/**
 * Decompress simple run-length encoded data.
 */
void unpackRuns (Reader reader, Writer& writer) {

	while (!reader.atEnd() && !writer.atEnd()) {

		const int code = reader.getByte();
		const int count = code & 127;

		if (!count) return;

		if (code & 128) writer.fill(reader.getByte(), count);
		else writer.copy(reader, count);

	}

}


/**
 * Decompress a full picture, parts of which may be the same as the row above them.
 */
void unpackPicture (Reader reader, Writer writer) {

	while (!reader.atEnd() && !writer.atEnd()) {

		const int code = reader.getByte();

		if (code & 128) {

			const int count = code - 127;

			writer.copyAbove((count == 128)? reader.getShort(): count);

		} else if (code & 64) {

			const int count = (code == 127)? reader.getShort(): code - 63;

			writer.fill(reader.getByte(), count);

		} else {

			for (int count = code + 1; count > 0; count--) {

				const int value = reader.getByte();

				writer.put((value == 255)? writer.above(): value);

			}

		}

	}

}


/**
 * Decompress the differences to the previous frame.
 *
 * @param above Whether or not parts may be the same as the row above them
 */
void unpackChanges (Reader reader, Writer writer, bool above) {

	bool skip = true;

	while (!reader.atEnd() && !writer.atEnd()) {

		if (skip) {

			const int count = reader.getByte();

			writer.skip((count == 255)? 255 + reader.getShort(): count);

		}

		const int code = reader.getByte();
		int count = code & 127;

		if (!code) return;

		// Two changes may follow each other

		skip = !(code & 128);

		if (count >= 64) {

			count = (count == 127)? reader.getShort(): count - 64;

			const int value = reader.getByte();

			if (!count) return;

			writer.fill(value, count);

		} else if (above && (count >= 32)) writer.copyAbove(count - 32);
		else writer.copy(reader, count);

	}

}


std::vector<unsigned char> loadData (File& file, int size) {

	std::unique_ptr<unsigned char[]> data(file.loadBlock(size));

	return std::vector<unsigned char>(data.get(), data.get() + size);

}

} // namespace


/**
 * Go to the image, animation or palette that the script refers to.
 *
 * @return File position at which to continue reading the script
 */
int JJ1Scene::seekData () {

	const int index = file->loadShort();
	const int position = file->tell();

	file->seek(dataOffset + 2 + (index * 4), true);

	const int start = file->loadInt();

	file->seek(start, true);

	return position;

}


/**
 * Load an image.
 *
 * @return Width and height (16-bit), and pixels
 */
std::vector<unsigned char> JJ1Scene::loadImage () {

	std::vector<unsigned char> image(PIXELS + 4);
	const int size = file->loadShort();
	const std::vector<unsigned char> data = loadData(*file, size);
	Writer writer(image.data(), image.size(), 0);

	unpackRuns(Reader(data), writer);

	return image;

}


/**
 * Play the sound that has been found in an animation.
 */
void JJ1Scene::playTaggedSound () {

	const size_t sound = file->loadChar();
	const int rate = file->loadShort();

	if ((sound < 1) || (sound > soundNames.size())) return;

	setSoundRate(static_cast<SE::Type>(sound), rate);
	playSound(static_cast<SE::Type>(sound));

}


/**
 * Load an animation, and draw its first image.
 *
 * @param animation The animation, the data of which starts at the current file position
 */
void JJ1Scene::loadAnimation (Animation& animation) {

	while (file->tell() + 4 <= file->getSize()) {

		const int start = file->tell();
		const int type = file->loadShort();
		const int size = file->loadShort();

		switch (type) {

			case tag('S', 'L'): // Sounds

				soundNames.resize(file->loadChar());

				for (size_t i = 0; i < soundNames.size(); i++) {

					std::unique_ptr<char[]> name(file->loadTerminatedString());

					soundNames[i] = name.get();
					resampleSound(i, name.get(), 22000);

				}

				break;

			case tag('S', 'T'): // Sound

				playTaggedSound();

				break;

			case tag('M', 'X'): // Music
				{
					std::unique_ptr<char[]> name(file->loadString(size));

					playMusic(name.get());
				}

				break;

			case tag('1', '1'): // Images
			case tag('1', 'L'):
			case tag('F', 'F'):
				{
					const std::vector<unsigned char> data = loadData(*file, size);
					Writer writer(target->pixels, PIXELS, 0);

					if (type == tag('1', '1')) unpackRuns(Reader(data), writer);
					else if (type == tag('1', 'L')) unpackPicture(Reader(data), writer);
					else unpackChanges(Reader(data), writer, true);
				}

				animation.image = start;
				animation.frames = animation.next = file->tell();

				return;

			default: // The palette, which the script sets, or unknown

				break;

		}

		file->seek(start + 4 + size, true);

	}

}


/**
 * Draw the next frame of an animation.
 *
 * @param animation The animation
 */
void JJ1Scene::playAnimation (Animation& animation) {

	file->seek(animation.next, true);

	while (file->tell() + 4 <= file->getSize()) {

		const int start = file->tell();
		const int type = file->loadShort();
		const int size = file->loadShort();

		animation.next = start + 4 + size;

		switch (type) {

			case tag('S', 'T'): // Sound

				playTaggedSound();

				break;

			case tag('R', 'R'): // Start again

				animation.next = animation.image;

				break;

			case 0: // Nothing changes

				return;

			case tag('R', 'B'): // Changes, the last of the animation
			case tag('R', 'C'):
			case tag('R', 'L'):

				animation.next = animation.frames;

				/* FALLTHROUGH */

			case tag('P', 'B'): // Changes
			case tag('F', 'F'):
			case tag('1', '1'): // Images
			case tag('R', 'N'):
			case tag('1', 'L'):
			case tag(']', '['):
				{
					const std::vector<unsigned char> data = loadData(*file, size);
					Writer writer(target->pixels, PIXELS, 0);
					Writer offsetWriter(target->pixels, PIXELS, animation.offset);

					if ((type == tag('R', 'B')) || (type == tag('P', 'B')))
						unpackChanges(Reader(data), offsetWriter, false);
					else if ((type == tag('R', 'C')) || (type == tag('F', 'F')))
						unpackChanges(Reader(data), writer, true);
					else if ((type == tag('1', '1')) || (type == tag('R', 'N')))
						unpackRuns(Reader(data), offsetWriter);
					else unpackPicture(Reader(data), writer);
				}

				return;

			case tag('_', 'E'): // End

				animation.active = false;

				return;

			default: // Unknown

				break;

		}

		file->seek(animation.next, true);

	}

	animation.active = false;

}

