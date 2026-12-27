import { gdut } from '../../data/gdut.js';
import { installCampus } from './campuses/provider.js';
import { gdutRegatta } from './campuses/gdut-regatta.js';

installCampus('gdut', gdut, gdutRegatta);
